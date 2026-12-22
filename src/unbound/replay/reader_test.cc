/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/reader.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/interpolate.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/sync/byte_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// reader.hpp: ReplayReader's world access across segments, its message indexes and the viewer rule,
// over files built record by record.
namespace unbound::replay {
namespace {

constexpr SnapshotSections k_sections = SnapshotSections::k_full | SnapshotSections::k_loadouts;
constexpr std::int64_t k_ms = 1'000'000;
// A ring-like file: the first world is not at 0.
constexpr std::int64_t k_origin_ns = 1'000 * k_ms;
constexpr std::int64_t k_step_ns = 100 * k_ms;

NanosecondI64 at(std::int64_t v) { return NanosecondI64{v * ns}; }

Record rec(RecordKind kind, std::int64_t time_ns, std::vector<std::byte> payload) {
    return Record{kind, at(time_ns), std::move(payload)};
}

std::vector<std::byte> viewerPayload(std::uint64_t id) {
    std::vector<std::byte> out(8);
    for (std::size_t i = 0; i < 8; ++i) out[i] = static_cast<std::byte>((id >> (8 * i)) & 0xFF);
    return out;
}

DecodedReplay decoded(std::vector<Record> const& records) {
    std::vector<std::byte> bytes = encodeHeader(Header{Role::k_server, Fidelity::k_low, "flat", 0});
    for (Record const& r : records) {
        std::vector<std::byte> const one = encodeRecord(r);
        bytes.insert(bytes.end(), one.begin(), one.end());
    }
    return decodeReplay(bytes);
}

// World n: two agents moving by known steps, one projectile, tick n * 10 ms.
WorldState worldN(std::int64_t n) {
    WorldState w;
    w.tick = tickFromNanos(n * 10 * k_ms);
    w.agents = {makeAgent(static_cast<double>(n) * 1000.0, 2000.0, 1),
                makeAgent(-500.0, static_cast<double>(n) * 400.0, 2)};
    ProjectileState p;
    p.spawn.id = 77;
    p.live.position = Vec3Point<ExactLength>{n * 200 * mm, 0 * mm, 1000 * mm};
    p.live.prev_position = p.live.position;
    w.projectiles = {p};
    return w;
}

std::int64_t timeOf(std::int64_t n) { return k_origin_ns + (n * k_step_ns); }

std::vector<std::byte> bytesOf(WorldState const& w) { return serializeWorldState(w, k_sections); }

// Worlds 0..11 at timeOf(n), a key at n = 0, 4 and 8 (three segments), deltas otherwise, with
// input key and delta records mixed in (the reader ignores them).
std::vector<Record> threeSegments() {
    std::vector<Record> out;
    std::vector<std::byte> previous;
    for (std::int64_t n = 0; n < 12; ++n) {
        std::vector<std::byte> const full = bytesOf(worldN(n));
        if (n % 4 == 0) {
            out.push_back(rec(RecordKind::k_world_key, timeOf(n), full));
            out.push_back(
                rec(RecordKind::k_input_key, timeOf(n), serializeWorldInput(WorldInput{})));
        } else {
            out.push_back(
                rec(RecordKind::k_world_delta, timeOf(n), encodeByteDelta(previous, full)));
            out.push_back(rec(RecordKind::k_input_delta, timeOf(n), {std::byte{1}}));
        }
        previous = full;
    }
    return out;
}

// --- worlds -------------------------------------------------------------------------------------

TEST(ReplayReaderTest, StartAndEndAreTheFirstAndLastWorldTimes) {
    ReplayReader const reader(decoded(threeSegments()));
    EXPECT_QUANTITY_EQ(at(timeOf(0)), reader.start());
    EXPECT_QUANTITY_EQ(at(timeOf(11)), reader.end());
    EXPECT_EQ(reader.header().map_stem, "flat");
}

TEST(ReplayReaderTest, WorldAtARecordTimeIsThatWorld) {
    ReplayReader reader(decoded(threeSegments()));
    for (std::int64_t n = 0; n < 12; ++n) {
        EXPECT_EQ(bytesOf(reader.worldAt(at(timeOf(n)))), bytesOf(worldN(n))) << n;
    }
}

TEST(ReplayReaderTest, WorldBetweenTwoRecordsIsTheirInterpolation) {
    ReplayReader reader(decoded(threeSegments()));
    for (std::int64_t n = 0; n < 11; ++n) {
        for (double f : {0.25, 0.5, 0.75}) {
            auto const offset = static_cast<std::int64_t>(f * static_cast<double>(k_step_ns));
            EXPECT_EQ(bytesOf(reader.worldAt(at(timeOf(n) + offset))),
                      bytesOf(interpolateWorld(worldN(n), worldN(n + 1), f)))
                << n << " " << f;
        }
    }
}

TEST(ReplayReaderTest, WorldAtClampsBeforeStartAndAfterEnd) {
    ReplayReader reader(decoded(threeSegments()));
    EXPECT_EQ(bytesOf(reader.worldAt(at(0))), bytesOf(worldN(0)));
    EXPECT_EQ(bytesOf(reader.worldAt(at(timeOf(11) + (50 * k_step_ns)))), bytesOf(worldN(11)));
}

// --- recorded presentation ----------------------------------------------------------------------

// The presentation recorded with world n: agent 1 dashed at world n's tick, a flag grabbed then.
WorldPresentation presentationN(std::int64_t n) {
    WorldPresentation p;
    p.agents[1].last_dash_at = worldN(n).tick;
    p.agents[1].spin_rising = n % 2 == 0;
    p.flags.resize(1);
    p.flags[0].grabbed_at = worldN(n).tick;
    return p;
}

constexpr SnapshotSections k_recorded = k_sections | SnapshotSections::k_presentation;

// Worlds 0..11 with their presentation, keys at n = 0, 4 and 8 and deltas otherwise.
std::vector<Record> threeSegmentsWithPresentation() {
    std::vector<Record> out;
    std::vector<std::byte> previous;
    for (std::int64_t n = 0; n < 12; ++n) {
        WorldPresentation const presentation = presentationN(n);
        std::vector<std::byte> const full =
            serializeWorldState(worldN(n), k_recorded, &presentation);
        out.push_back(n % 4 == 0 ? rec(RecordKind::k_world_key, timeOf(n), full)
                                 : rec(RecordKind::k_world_delta, timeOf(n),
                                       encodeByteDelta(previous, full)));
        previous = full;
    }
    return out;
}

void expectPresentationOf(WorldPresentation const& got, std::int64_t n) {
    WorldPresentation const want = presentationN(n);
    ASSERT_EQ(got.agents.size(), want.agents.size()) << n;
    ASSERT_EQ(got.agents.count(1), 1u) << n;
    EXPECT_EQ(got.agents.at(1).last_dash_at, want.agents.at(1).last_dash_at) << n;
    EXPECT_EQ(got.agents.at(1).spin_rising, want.agents.at(1).spin_rising) << n;
    ASSERT_EQ(got.flags.size(), 1u) << n;
    EXPECT_EQ(got.flags[0].grabbed_at, want.flags[0].grabbed_at) << n;
}

TEST(ReplayReaderPresentationTest, AtARecordTimeIsThatRecordsPresentation) {
    ReplayReader reader(decoded(threeSegmentsWithPresentation()));
    for (std::int64_t n = 0; n < 12; ++n)
        expectPresentationOf(reader.presentationAt(at(timeOf(n))), n);
}

TEST(ReplayReaderPresentationTest, BetweenRecordsIsTheEarlierRecordsNotInterpolated) {
    ReplayReader reader(decoded(threeSegmentsWithPresentation()));
    for (std::int64_t n = 0; n < 11; ++n) {
        expectPresentationOf(reader.presentationAt(at(timeOf(n) + (k_step_ns / 2))), n);
        expectPresentationOf(reader.presentationAt(at(timeOf(n + 1) - 1)), n);
    }
}

TEST(ReplayReaderPresentationTest, ClampsBeforeStartAndAfterEnd) {
    ReplayReader reader(decoded(threeSegmentsWithPresentation()));
    expectPresentationOf(reader.presentationAt(at(0)), 0);
    expectPresentationOf(reader.presentationAt(at(timeOf(11) + (50 * k_step_ns))), 11);
}

TEST(ReplayReaderPresentationTest, JumpingBackAcrossSegmentsGivesTheSamePresentation) {
    ReplayReader reader(decoded(threeSegmentsWithPresentation()));
    for (std::int64_t n : {11, 2, 9, 0, 5, 3}) {
        expectPresentationOf(reader.presentationAt(at(timeOf(n))), n);
    }
}

TEST(ReplayReaderPresentationTest, ARecordWithoutPresentationGivesAnEmptyOne) {
    ReplayReader reader(decoded(threeSegments()));
    for (std::int64_t n : {0, 5, 11}) {
        WorldPresentation const got = reader.presentationAt(at(timeOf(n)));
        EXPECT_TRUE(got.agents.empty()) << n;
        EXPECT_TRUE(got.flags.empty()) << n;
    }
}

TEST(ReplayReaderPresentationTest, ThePresentationSectionDoesNotChangeTheWorlds) {
    ReplayReader with(decoded(threeSegmentsWithPresentation()));
    ReplayReader without(decoded(threeSegments()));
    for (std::int64_t n = 0; n < 12; ++n) {
        EXPECT_EQ(bytesOf(with.worldAt(at(timeOf(n)))), bytesOf(without.worldAt(at(timeOf(n)))))
            << n;
    }
}

TEST(ReplayReaderTest, ABackwardSweepOverThreeSegmentsEqualsAForwardSweep) {
    constexpr std::int64_t k_sweep_step = 30 * k_ms;
    std::vector<std::vector<std::byte>> forward;
    {
        ReplayReader reader(decoded(threeSegments()));
        for (std::int64_t t = timeOf(0); t <= timeOf(11); t += k_sweep_step) {
            forward.push_back(bytesOf(reader.worldAt(at(t))));
        }
    }
    ReplayReader reader(decoded(threeSegments()));
    std::vector<std::vector<std::byte>> backward(forward.size());
    for (std::size_t i = forward.size(); i-- > 0;) {
        std::int64_t const t = timeOf(0) + (static_cast<std::int64_t>(i) * k_sweep_step);
        backward[i] = bytesOf(reader.worldAt(at(t)));
    }
    EXPECT_EQ(backward, forward);
}

TEST(ReplayReaderTest, JumpingBetweenSegmentsInAnyOrderGivesTheSameWorlds) {
    ReplayReader reader(decoded(threeSegments()));
    for (std::int64_t n : {11, 0, 6, 2, 9, 5, 0, 11, 3}) {
        EXPECT_EQ(bytesOf(reader.worldAt(at(timeOf(n)))), bytesOf(worldN(n))) << n;
    }
}

TEST(ReplayReaderTest, AmongWorldsSharingATimeTheLastInFileOrderCounts) {
    std::vector<std::byte> const w0 = bytesOf(worldN(0));
    std::vector<std::byte> const w1 = bytesOf(worldN(1));
    std::vector<std::byte> const w2 = bytesOf(worldN(2));
    ReplayReader reader(
        decoded({rec(RecordKind::k_world_key, timeOf(0), w0),
                 rec(RecordKind::k_world_delta, timeOf(0), encodeByteDelta(w0, w1)),
                 rec(RecordKind::k_world_delta, timeOf(1), encodeByteDelta(w1, w2))}));
    EXPECT_EQ(bytesOf(reader.worldAt(at(timeOf(0)))), w1);
    EXPECT_EQ(bytesOf(reader.worldAt(at(timeOf(0) + (k_step_ns / 2)))),
              bytesOf(interpolateWorld(worldN(1), worldN(2), 0.5)));
}

TEST(ReplayReaderTest, OrphanDeltasBeforeTheFirstKeyAreIgnored) {
    std::vector<std::byte> const w0 = bytesOf(worldN(0));
    std::vector<std::byte> const w1 = bytesOf(worldN(1));
    ReplayReader reader(
        decoded({rec(RecordKind::k_world_delta, 0, encodeByteDelta(w1, w0)),
                 rec(RecordKind::k_world_key, timeOf(0), w0),
                 rec(RecordKind::k_world_delta, timeOf(1), encodeByteDelta(w0, w1))}));
    EXPECT_QUANTITY_EQ(at(timeOf(0)), reader.start());
    EXPECT_QUANTITY_EQ(at(timeOf(1)), reader.end());
    EXPECT_EQ(bytesOf(reader.worldAt(at(0))), w0);
}

TEST(ReplayReaderTest, AFileOfOnlyOrphanDeltasHasNoWorld) {
    std::vector<std::byte> const w0 = bytesOf(worldN(0));
    std::vector<std::byte> const w1 = bytesOf(worldN(1));
    try {
        ReplayReader const reader(
            decoded({rec(RecordKind::k_world_delta, 0, encodeByteDelta(w0, w1))}));
        ADD_FAILURE() << "no throw";
    } catch (std::runtime_error const& e) {
        EXPECT_EQ(std::string(e.what()), "replay has no world");
    }
}

TEST(ReplayReaderTest, AFileWithoutWorldRecordsHasNoWorld) {
    EXPECT_THROW(ReplayReader(decoded({})), std::runtime_error);
    EXPECT_THROW(ReplayReader(decoded({rec(RecordKind::k_message, 0,
                                           encodeChatLine(ChatLine{1, ChatScope::k_all, "hi"}))})),
                 std::runtime_error);
}

TEST(ReplayReaderTest, ACorruptDeltaMakesWorldAtThrow) {
    std::vector<std::byte> const w0 = bytesOf(worldN(0));
    std::vector<std::byte> broken = encodeByteDelta(w0, bytesOf(worldN(1)));
    broken.resize(broken.size() / 2);
    ReplayReader reader(decoded({rec(RecordKind::k_world_key, timeOf(0), w0),
                                 rec(RecordKind::k_world_delta, timeOf(1), broken)}));
    EXPECT_THROW((void)reader.worldAt(at(timeOf(1))), std::runtime_error);
}

// --- messages -----------------------------------------------------------------------------------

std::vector<std::byte> roster(char const* name) {
    return encodeRoster({AgentIdentity{.agent_id = 1, .name = name}});
}
std::vector<std::byte> stats(std::int64_t kills) {
    ScoreEntryData row;
    row.agent_id = 1;
    row.kills = kills;
    return encodeStats({row});
}
std::vector<std::byte> chat(char const* text) {
    return encodeChatLine(ChatLine{1, ChatScope::k_all, text});
}
// The empty datagram: messageType rejects it whatever the tag table holds.
std::vector<std::byte> const k_garbage{};

std::vector<Record> withMessages() {
    return {rec(RecordKind::k_world_key, timeOf(0), bytesOf(worldN(0))),
            rec(RecordKind::k_message, timeOf(1), roster("first")),
            rec(RecordKind::k_message, timeOf(1), chat("c1")),
            rec(RecordKind::k_message, timeOf(2), stats(3)),
            rec(RecordKind::k_message, timeOf(2), chat("c2")),
            rec(RecordKind::k_message, timeOf(2), k_garbage),
            rec(RecordKind::k_message, timeOf(3), roster("second")),
            rec(RecordKind::k_message, timeOf(3), roster("third")),
            rec(RecordKind::k_message, timeOf(3), chat("c3")),
            rec(RecordKind::k_world_key, timeOf(4), bytesOf(worldN(4)))};
}

TEST(ReplayReaderTest, ConvergentAtIsAbsentBeforeATypeAppears) {
    ReplayReader const reader(decoded(withMessages()));
    EXPECT_TRUE(reader.convergentAt(at(timeOf(0))).empty());
    EXPECT_EQ(reader.convergentAt(at(timeOf(1))),
              (std::vector<std::vector<std::byte>>{roster("first")}));
}

TEST(ReplayReaderTest, ConvergentAtOrdersByTypeAndTheLatestWins) {
    ReplayReader const reader(decoded(withMessages()));
    ASSERT_LT(static_cast<int>(MessageType::k_roster), static_cast<int>(MessageType::k_stats));
    EXPECT_EQ(reader.convergentAt(at(timeOf(2))),
              (std::vector<std::vector<std::byte>>{roster("first"), stats(3)}));
    // Two rosters share timeOf(3): the later in file order wins.
    EXPECT_EQ(reader.convergentAt(at(timeOf(3) + 1)),
              (std::vector<std::vector<std::byte>>{roster("third"), stats(3)}));
}

std::vector<std::vector<std::byte>> datagrams(std::vector<TimedMessage> const& messages) {
    std::vector<std::vector<std::byte>> out;
    for (TimedMessage const& m : messages) out.push_back(m.datagram);
    return out;
}

TEST(ReplayReaderTest, OneShotsForwardAreOpenAtFromClosedAtToInFileOrder) {
    ReplayReader const reader(decoded(withMessages()));
    std::vector<TimedMessage> const got = reader.oneShotsBetween(at(timeOf(1)), at(timeOf(3)));
    EXPECT_EQ(datagrams(got), (std::vector<std::vector<std::byte>>{chat("c2"), chat("c3")}));
    ASSERT_EQ(got.size(), 2u);
    EXPECT_QUANTITY_EQ(at(timeOf(2)), got[0].time);
    EXPECT_QUANTITY_EQ(at(timeOf(3)), got[1].time);
}

TEST(ReplayReaderTest, OneShotsBackwardAreClosedAtToOpenAtFromNewestFirst) {
    ReplayReader const reader(decoded(withMessages()));
    EXPECT_EQ(datagrams(reader.oneShotsBetween(at(timeOf(3)), at(timeOf(1)))),
              (std::vector<std::vector<std::byte>>{chat("c2"), chat("c1")}));
}

TEST(ReplayReaderTest, OneShotsBetweenEqualTimesAreNone) {
    ReplayReader const reader(decoded(withMessages()));
    EXPECT_TRUE(reader.oneShotsBetween(at(timeOf(2)), at(timeOf(2))).empty());
}

TEST(ReplayReaderTest, OneShotsNeverHoldConvergentOrUnreadableMessages) {
    ReplayReader const reader(decoded(withMessages()));
    EXPECT_EQ(datagrams(reader.oneShotsBetween(at(0), at(timeOf(4)))),
              (std::vector<std::vector<std::byte>>{chat("c1"), chat("c2"), chat("c3")}));
}

// A client file's start: messages at time 0, before the first world key at a later time.
TEST(ReplayReaderTest, MessagesBeforeTheFirstWorldKeyAreReadableAndDoNotMoveTheStart) {
    ReplayReader reader(decoded({
        rec(RecordKind::k_message, 0, roster("early")),
        rec(RecordKind::k_message, 0, chat("connecting")),
        rec(RecordKind::k_world_key, timeOf(1), bytesOf(worldN(1))),
        rec(RecordKind::k_message, timeOf(2), chat("later")),
        rec(RecordKind::k_world_key, timeOf(4), bytesOf(worldN(4))),
    }));
    ASSERT_TRUE(reader.hasWorld());
    EXPECT_QUANTITY_EQ(at(timeOf(1)), reader.start());
    EXPECT_EQ(reader.worldAt(reader.start()).tick, worldN(1).tick);
    EXPECT_EQ(reader.convergentAt(reader.start()),
              (std::vector<std::vector<std::byte>>{roster("early")}));
    EXPECT_EQ(datagrams(reader.oneShotsBetween(at(-1), at(timeOf(4)))),
              (std::vector<std::vector<std::byte>>{chat("connecting"), chat("later")}));
}

TEST(ReplayReaderTest, ScanReplaysWorldSpanIsTheReadersStartToEnd) {
    std::vector<Record> records = {rec(RecordKind::k_message, 0, chat("early"))};
    std::vector<Record> const segments = threeSegments();
    records.insert(records.end(), segments.begin(), segments.end());
    records.push_back(rec(RecordKind::k_message, timeOf(13), chat("late")));
    std::vector<std::byte> bytes =
        encodeHeader(Header{Role::k_client, Fidelity::k_high, "flat", 0});
    for (Record const& r : records) {
        std::vector<std::byte> const one = encodeRecord(r);
        bytes.insert(bytes.end(), one.begin(), one.end());
    }
    ReplayScan const scan = scanReplay(bytes);
    ReplayReader const reader(decodeReplay(bytes));
    EXPECT_QUANTITY_EQ(scan.world_start, reader.start());
    EXPECT_QUANTITY_EQ(scan.world_end, reader.end());
}

// --- viewer -------------------------------------------------------------------------------------

TEST(ReplayReaderTest, ViewerFollowsTheLatestViewerOfTheKeyframeGroup) {
    std::vector<std::byte> const w0 = bytesOf(worldN(0));
    std::vector<std::byte> const w1 = bytesOf(worldN(1));
    ReplayReader const reader(decoded({
        rec(RecordKind::k_world_key, timeOf(0), w0),
        rec(RecordKind::k_viewer, timeOf(0), viewerPayload(5)),
        rec(RecordKind::k_world_delta, timeOf(1), encodeByteDelta(w0, w1)),
        rec(RecordKind::k_viewer, timeOf(2), viewerPayload(6)),
        rec(RecordKind::k_world_key, timeOf(4), w0),  // a group without a viewer
        rec(RecordKind::k_world_key, timeOf(8), w0),
        rec(RecordKind::k_viewer, timeOf(8), viewerPayload(7)),
        rec(RecordKind::k_viewer, timeOf(9), {std::byte{1}, std::byte{2}}),  // not 8 bytes
        rec(RecordKind::k_world_key, timeOf(10), w0),
    }));
    EXPECT_EQ(reader.viewerAt(at(timeOf(0))), std::optional<std::uint64_t>{5});
    EXPECT_EQ(reader.viewerAt(at(timeOf(1))), std::optional<std::uint64_t>{5});
    EXPECT_EQ(reader.viewerAt(at(timeOf(3))), std::optional<std::uint64_t>{6});
    EXPECT_EQ(reader.viewerAt(at(timeOf(4))), std::nullopt);
    EXPECT_EQ(reader.viewerAt(at(timeOf(6))), std::nullopt);
    EXPECT_EQ(reader.viewerAt(at(timeOf(8))), std::optional<std::uint64_t>{7});
    EXPECT_EQ(reader.viewerAt(at(timeOf(9))), std::optional<std::uint64_t>{7});
    EXPECT_EQ(reader.viewerAt(at(timeOf(10))), std::nullopt);
}

TEST(ReplayReaderTest, BeforeTheFirstKeyTheLatestViewerCounts) {
    ReplayReader const reader(decoded({
        rec(RecordKind::k_viewer, 0, viewerPayload(9)),
        rec(RecordKind::k_world_key, timeOf(0), bytesOf(worldN(0))),
    }));
    EXPECT_EQ(reader.viewerAt(at(timeOf(0) - 1)), std::optional<std::uint64_t>{9});
    EXPECT_EQ(reader.viewerAt(at(timeOf(0))), std::nullopt);
}

TEST(ReplayReaderTest, AFileWithoutViewerRecordsHasNoViewer) {
    ReplayReader const reader(decoded(threeSegments()));
    EXPECT_EQ(reader.viewerAt(at(timeOf(0))), std::nullopt);
    EXPECT_EQ(reader.viewerAt(at(timeOf(11))), std::nullopt);
}

// --- Append ----------------------------------------------------------------

// threeSegments with an orphan delta first, then messages and viewers interleaved: every index
// the reader keeps has entries on both sides of any split point.
std::vector<Record> richFile() {
    std::vector<Record> out;
    out.push_back(
        rec(RecordKind::k_world_delta, 0, encodeByteDelta(bytesOf(worldN(1)), bytesOf(worldN(0)))));
    out.push_back(rec(RecordKind::k_viewer, 0, viewerPayload(4)));
    int i = 0;
    for (Record const& r : threeSegments()) {
        out.push_back(r);
        std::int64_t const t = r.time.numerical_value_in(ns);
        if (r.kind == RecordKind::k_world_key || r.kind == RecordKind::k_world_delta) {
            ++i;
            if (i % 3 == 0) out.push_back(rec(RecordKind::k_message, t, chat("c")));
            if (i % 4 == 1) out.push_back(rec(RecordKind::k_message, t, stats(i)));
            if (i % 5 == 2) out.push_back(rec(RecordKind::k_viewer, t, viewerPayload(10 + i)));
        }
    }
    return out;
}

// Asserts every query of `got` equals the whole-file reader's over the file's time span.
void expectSameAnswers(ReplayReader& got, ReplayReader& whole, std::string const& label) {
    EXPECT_QUANTITY_EQ(whole.start(), got.start()) << label;
    EXPECT_QUANTITY_EQ(whole.end(), got.end()) << label;
    constexpr std::int64_t k_probe_step = 35 * k_ms;
    for (std::int64_t t = 0; t <= timeOf(12); t += k_probe_step) {
        EXPECT_EQ(bytesOf(got.worldAt(at(t))), bytesOf(whole.worldAt(at(t)))) << label << " " << t;
        EXPECT_EQ(got.convergentAt(at(t)), whole.convergentAt(at(t))) << label << " " << t;
        EXPECT_EQ(got.viewerAt(at(t)), whole.viewerAt(at(t))) << label << " " << t;
        EXPECT_EQ(datagrams(got.oneShotsBetween(at(0), at(t))),
                  datagrams(whole.oneShotsBetween(at(0), at(t))))
            << label << " " << t;
        EXPECT_EQ(datagrams(got.oneShotsBetween(at(t), at(0))),
                  datagrams(whole.oneShotsBetween(at(t), at(0))))
            << label << " " << t;
    }
}

// Finds the index of the first record of `kind` at or after `from`.
std::size_t indexOf(std::vector<Record> const& records, RecordKind kind, std::size_t from) {
    for (std::size_t i = from; i < records.size(); ++i) {
        if (records[i].kind == kind) return i;
    }
    return records.size();
}

TEST(ReplayReaderAppendTest, APrefixPlusAppendAnswersLikeTheWholeFile) {
    std::vector<Record> const all = richFile();
    std::size_t const first_key = indexOf(all, RecordKind::k_world_key, 0);
    std::size_t const second_key = indexOf(all, RecordKind::k_world_key, first_key + 1);
    ASSERT_LT(second_key, all.size());
    // Right after the first key; inside the first segment; right before the second key (so the
    // appended part starts at a key); right after it; all but the last record.
    for (std::size_t const k :
         {first_key + 1, first_key + 4, second_key, second_key + 1, all.size() - 1}) {
        std::vector<Record> const head(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(k));
        std::vector<Record> const tail(all.begin() + static_cast<std::ptrdiff_t>(k), all.end());
        ReplayReader whole(decoded(all));
        ReplayReader got(decoded(head));
        // Warm the cache on the prefix, so a cached segment has to be extended.
        (void)got.worldAt(got.end());
        (void)got.worldAt(got.start());
        got.append(tail);
        expectSameAnswers(got, whole, "split " + std::to_string(k));
    }
}

TEST(ReplayReaderAppendTest, AnEmptyReaderFedRecordByRecordAnswersLikeTheWholeFile) {
    std::vector<Record> const all = richFile();
    ReplayReader whole(decoded(all));
    ReplayReader got(decoded(all).header);
    for (Record const& r : all) {
        got.append({r});
        if (got.hasWorld()) (void)got.worldAt(got.end());  // keep the cache busy while growing
    }
    expectSameAnswers(got, whole, "record by record");
}

TEST(ReplayReaderAppendTest, AnEmptyReaderHasNoWorldUntilAKeyArrives) {
    Header const header{Role::k_client, Fidelity::k_low, "flat", 7};
    ReplayReader reader(header);
    EXPECT_FALSE(reader.hasWorld());
    EXPECT_EQ(reader.header().map_stem, "flat");
    std::vector<std::byte> const w0 = bytesOf(worldN(0));
    reader.append({rec(RecordKind::k_world_delta, 0, encodeByteDelta(bytesOf(worldN(1)), w0)),
                   rec(RecordKind::k_message, 0, roster("early")),
                   rec(RecordKind::k_viewer, 0, viewerPayload(3))});
    EXPECT_FALSE(reader.hasWorld());
    // Already answered before any world.
    EXPECT_EQ(reader.convergentAt(at(0)), (std::vector<std::vector<std::byte>>{roster("early")}));
    EXPECT_EQ(reader.viewerAt(at(0)), std::optional<std::uint64_t>{3});
    reader.append({rec(RecordKind::k_world_key, timeOf(0), w0)});
    ASSERT_TRUE(reader.hasWorld());
    EXPECT_QUANTITY_EQ(at(timeOf(0)), reader.start());
    EXPECT_QUANTITY_EQ(at(timeOf(0)), reader.end());
    EXPECT_EQ(bytesOf(reader.worldAt(at(timeOf(0)))), w0);
}

TEST(ReplayReaderAppendTest, AppendingNothingChangesNothing) {
    ReplayReader reader(decoded(threeSegments()));
    reader.append({});
    EXPECT_QUANTITY_EQ(at(timeOf(11)), reader.end());
    EXPECT_EQ(bytesOf(reader.worldAt(at(timeOf(11)))), bytesOf(worldN(11)));
}

// --- dropBefore ----------------------------------------------------------------------------------

// Worlds with their presentation, keys at n = 0, 4 and 8, and at every world a chat line, at every
// second one a stats table, at world 1 the only roster, and a viewer at the start and after n = 6.
std::vector<Record> droppableFile() {
    std::vector<Record> out;
    std::int64_t n = 0;
    for (Record const& r : threeSegmentsWithPresentation()) {
        std::int64_t const t = r.time.numerical_value_in(ns);
        out.push_back(r);
        if (n == 0 || n == 4 || n == 6 || n == 8) {
            out.push_back(
                rec(RecordKind::k_viewer, t, viewerPayload(static_cast<std::uint64_t>(n) + 10)));
        }
        if (n == 1) out.push_back(rec(RecordKind::k_message, t, roster("only")));
        if (n % 2 == 1) out.push_back(rec(RecordKind::k_message, t, stats(n)));
        out.push_back(rec(RecordKind::k_message, t + 1, chat(std::to_string(n).c_str())));
        ++n;
    }
    return out;
}

// Every query of `got` at or after world `first` equals the whole reader's; the one-shots start
// there.
void expectSameFrom(ReplayReader& got, ReplayReader& whole, std::int64_t first) {
    EXPECT_QUANTITY_EQ(at(timeOf(first)), got.start());
    EXPECT_QUANTITY_EQ(whole.end(), got.end());
    for (std::int64_t t = timeOf(first); t <= timeOf(12); t += 35 * k_ms) {
        SCOPED_TRACE(t);
        EXPECT_EQ(bytesOf(got.worldAt(at(t))), bytesOf(whole.worldAt(at(t))));
        WorldPresentation const a = got.presentationAt(at(t));
        WorldPresentation const b = whole.presentationAt(at(t));
        ASSERT_EQ(a.agents.count(1), 1u);
        EXPECT_EQ(a.agents.at(1).last_dash_at, b.agents.at(1).last_dash_at);
        EXPECT_EQ(got.convergentAt(at(t)), whole.convergentAt(at(t)));
        EXPECT_EQ(got.viewerAt(at(t)), whole.viewerAt(at(t)));
        EXPECT_EQ(datagrams(got.oneShotsBetween(at(0), at(t))),
                  datagrams(whole.oneShotsBetween(at(timeOf(first) - 1), at(t))));
    }
}

TEST(ReplayReaderDropTest, KeepsEveryAnswerFromTheLastKeyAtOrBeforeTheTime) {
    std::vector<Record> const all = droppableFile();
    struct Case {
        std::int64_t t;
        std::int64_t first;
    };
    for (Case const& c : {Case{timeOf(4), 4}, Case{timeOf(6) + 1, 4}, Case{timeOf(8) - 1, 4},
                          Case{timeOf(8), 8}, Case{timeOf(50), 8}}) {
        SCOPED_TRACE(c.t);
        ReplayReader whole(decoded(all));
        ReplayReader got(decoded(all));
        (void)got.worldAt(at(timeOf(1)));  // segments to drop and to keep are cached
        (void)got.worldAt(at(timeOf(9)));
        got.dropBefore(at(c.t));
        expectSameFrom(got, whole, c.first);
    }
}

TEST(ReplayReaderDropTest, WithNoKeyOrOnlyTheFirstAtOrBeforeTheTimeNothingChanges) {
    std::vector<Record> const all = droppableFile();
    for (std::int64_t const t : {std::int64_t{0}, timeOf(0) - 1, timeOf(0), timeOf(4) - 1}) {
        SCOPED_TRACE(t);
        ReplayReader whole(decoded(all));
        ReplayReader got(decoded(all));
        got.dropBefore(at(t));
        expectSameFrom(got, whole, 0);
    }
}

TEST(ReplayReaderDropTest, AppendsAndFurtherDropsGoOnAsBefore) {
    std::vector<Record> const all = droppableFile();
    // The split lies inside the second segment, so the first append extends a cached segment.
    std::size_t split = 0;
    while (all[split].time <= at(timeOf(5))) ++split;
    ReplayReader whole(decoded(all));
    ReplayReader got(decoded({all.begin(), all.begin() + static_cast<std::ptrdiff_t>(split)}));
    got.dropBefore(at(timeOf(5)));
    EXPECT_EQ(bytesOf(got.worldAt(at(timeOf(5)))), bytesOf(worldN(5)));
    got.append({all.begin() + static_cast<std::ptrdiff_t>(split), all.end()});
    expectSameFrom(got, whole, 4);
    got.dropBefore(at(timeOf(9)));
    expectSameFrom(got, whole, 8);
}

// --- recorded inputs (inputsAt) ------------------------------------------------------------------

constexpr std::int64_t k_tick_ns = 10 * k_ms;

std::int64_t tickTime(std::int64_t n) { return k_origin_ns + (n * k_tick_ns); }

std::uint64_t trackId(std::int64_t n, std::size_t k) {
    return (100 * (k + 1)) + static_cast<std::uint64_t>(n);
}

// World n of an input track: `agents` agents with ids trackId(n, k), so that every world names
// its agents differently and an input's ids show which world they were taken from.
WorldState trackWorld(std::int64_t n, std::size_t agents) {
    WorldState w;
    w.tick = tickFromNanos(n * k_tick_ns);
    for (std::size_t k = 0; k < agents; ++k) {
        w.agents.push_back(makeAgent(static_cast<double>(n) * 10.0, 2000.0, trackId(n, k)));
    }
    return w;
}

// The controls of agent k in the input recorded at tick n: agent 0 walks forward on even ticks,
// agent 1 jets up and holds fire on every tick; each looks along a yaw that names the tick.
PlayerInputState trackInput(std::int64_t n, std::size_t k) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(n * k_tick_ns);
    in.controls.view_yaw = static_cast<std::uint16_t>((1000 * k) + static_cast<std::size_t>(n));
    if (k == 0) {
        in.controls.move_forward = n % 2 == 0;
    } else {
        in.controls.jet_held = true;
        in.controls.thrust_z = 1;
        in.controls.fire_held = true;
    }
    return in;
}

// A server recording: world n at tickTime(n) for n in [0, ticks), and from n = 1 on the input
// `input(n)` (when set) at the same time. World and input keys every `key_period` records of
// their kind, deltas otherwise.
struct InputTrack {
    std::int64_t ticks = 12;
    std::int64_t key_period = 4;
    std::function<std::size_t(std::int64_t)> agents = [](std::int64_t) { return std::size_t{2}; };
    std::function<std::optional<WorldInput>(std::int64_t)> input = [](std::int64_t n) {
        return std::optional<WorldInput>(
            WorldInput{{AgentInput(trackInput(n, 0)), AgentInput(trackInput(n, 1))}});
    };

    [[nodiscard]] std::vector<Record> records() const {
        std::vector<Record> out;
        std::vector<std::byte> previous_world;
        std::vector<std::byte> previous_input;
        std::int64_t inputs_written = 0;
        for (std::int64_t n = 0; n < ticks; ++n) {
            std::vector<std::byte> const world = bytesOf(trackWorld(n, agents(n)));
            out.push_back(n % key_period == 0 ? rec(RecordKind::k_world_key, tickTime(n), world)
                                              : rec(RecordKind::k_world_delta, tickTime(n),
                                                    encodeByteDelta(previous_world, world)));
            previous_world = world;
            if (n == 0) continue;
            std::optional<WorldInput> const in = input(n);
            if (!in) continue;
            std::vector<std::byte> const bytes = serializeWorldInput(*in);
            out.push_back(inputs_written % key_period == 0
                              ? rec(RecordKind::k_input_key, tickTime(n), bytes)
                              : rec(RecordKind::k_input_delta, tickTime(n),
                                    encodeByteDelta(previous_input, bytes)));
            previous_input = bytes;
            ++inputs_written;
        }
        return out;
    }
};

DecodedReplay decodedAs(Fidelity fidelity, std::vector<Record> const& records) {
    std::vector<std::byte> bytes = encodeHeader(Header{Role::k_server, fidelity, "flat", 0});
    for (Record const& r : records) {
        std::vector<std::byte> const one = encodeRecord(r);
        bytes.insert(bytes.end(), one.begin(), one.end());
    }
    return decodeReplay(bytes);
}

ReplayReader highReader(InputTrack const& track) {
    return ReplayReader(decodedAs(Fidelity::k_high, track.records()));
}

std::vector<std::byte> controlsBytes(PlayerControls const& controls) {
    return serializePlayerInput(PlayerInputState{controls, {}});
}

// The result is the track's default input of tick n: ids of world n - 1, controls of tick n.
void expectTick(std::vector<RecordedAgentInput> const& got, std::int64_t n) {
    ASSERT_EQ(got.size(), 2u) << "tick " << n;
    for (std::size_t k = 0; k < 2; ++k) {
        EXPECT_EQ(got[k].agent_id, trackId(n - 1, k)) << "tick " << n << " agent " << k;
        EXPECT_EQ(controlsBytes(got[k].input.controls), controlsBytes(trackInput(n, k).controls))
            << "tick " << n << " agent " << k;
    }
}

NanosecondI64 hold(std::int64_t ms) { return at(ms * k_ms); }

TEST(ReplayReaderInputsTest, BetweenTicksIsTheTickBeforeWithTheIdsOfTheWorldItStepped) {
    ReplayReader reader = highReader(InputTrack{});
    for (std::int64_t n = 1; n < 11; ++n) {
        expectTick(reader.inputsAt(at(tickTime(n) + (k_tick_ns / 2)), hold(0)), n);
    }
}

TEST(ReplayReaderInputsTest, EachAgentGetsItsOwnControls) {
    ReplayReader reader = highReader(InputTrack{});
    std::vector<RecordedAgentInput> const got = reader.inputsAt(at(tickTime(6)), hold(0));
    ASSERT_EQ(got.size(), 2u);
    EXPECT_TRUE(got[0].input.controls.move_forward);
    EXPECT_FALSE(got[0].input.controls.jet_held);
    EXPECT_EQ(got[0].input.controls.thrust_z, 0);
    EXPECT_FALSE(got[0].input.controls.fire_held);
    EXPECT_EQ(got[0].input.controls.view_yaw, 6);
    EXPECT_FALSE(got[1].input.controls.move_forward);
    EXPECT_TRUE(got[1].input.controls.jet_held);
    EXPECT_EQ(got[1].input.controls.thrust_z, 1);
    EXPECT_TRUE(got[1].input.controls.fire_held);
    EXPECT_EQ(got[1].input.controls.view_yaw, 1006);
}

TEST(ReplayReaderInputsTest, AtOrBeforeTheStartIsEmpty) {
    ReplayReader reader = highReader(InputTrack{});
    EXPECT_TRUE(reader.inputsAt(reader.start(), hold(200)).empty());
    EXPECT_TRUE(reader.inputsAt(at(0), hold(200)).empty());
    EXPECT_TRUE(reader.inputsAt(at(tickTime(0) + (k_tick_ns / 2)), hold(200)).empty());
}

TEST(ReplayReaderInputsTest, PastTheEndIsTheLastTick) {
    ReplayReader reader = highReader(InputTrack{});
    expectTick(reader.inputsAt(reader.end() + hold(500), hold(0)), 11);
}

TEST(ReplayReaderInputsTest, ExactlyOnARecordTimeIsThatTick) {
    ReplayReader reader = highReader(InputTrack{});
    for (std::int64_t n = 1; n < 12; ++n) expectTick(reader.inputsAt(at(tickTime(n)), hold(0)), n);
}

TEST(ReplayReaderInputsTest, ALowFileHasNoInputs) {
    std::vector<Record> worlds_only;
    for (Record const& r : InputTrack{}.records()) {
        if (r.kind == RecordKind::k_world_key || r.kind == RecordKind::k_world_delta) {
            worlds_only.push_back(r);
        }
    }
    ReplayReader reader(decodedAs(Fidelity::k_low, worlds_only));
    for (std::int64_t n = 0; n < 12; ++n) {
        EXPECT_TRUE(reader.inputsAt(at(tickTime(n) + 1), hold(200)).empty()) << n;
    }
}

TEST(ReplayReaderInputsTest, AHighFileWithoutInputRecordsHasNoInputs) {
    InputTrack track;
    track.input = [](std::int64_t) { return std::optional<WorldInput>(); };
    ReplayReader reader = highReader(track);
    for (std::int64_t n = 0; n < 12; ++n) {
        EXPECT_TRUE(reader.inputsAt(at(tickTime(n) + 1), hold(200)).empty()) << n;
    }
}

TEST(ReplayReaderInputsTest, ATickWhoseSteppedWorldHasAnotherAgentCountIsEmpty) {
    InputTrack track;
    // World 5 has three agents; the input of tick 6 (which stepped world 5) has two entries.
    track.agents = [](std::int64_t n) { return n == 5 ? std::size_t{3} : std::size_t{2}; };
    ReplayReader reader = highReader(track);
    EXPECT_TRUE(reader.inputsAt(at(tickTime(6)), hold(0)).empty());
    expectTick(reader.inputsAt(at(tickTime(5)), hold(0)), 5);
    expectTick(reader.inputsAt(at(tickTime(8)), hold(0)), 8);
}

TEST(ReplayReaderInputsTest, ADecidingEntrysEdgeIntentsAreCopied) {
    InputTrack track;
    track.input = [](std::int64_t n) {
        PlayerInputState deciding = trackInput(n, 1);
        if (n == 5) {
            deciding.intents.jump_pressed = true;
            deciding.intents.dash_pressed = true;
            deciding.intents.fire_pressed = true;
            deciding.intents.reload_pressed = true;
        }
        return std::optional<WorldInput>(
            WorldInput{{AgentInput(trackInput(n, 0)), AgentInput(deciding)}});
    };
    ReplayReader reader = highReader(track);
    std::vector<RecordedAgentInput> const got = reader.inputsAt(at(tickTime(5)), hold(0));
    ASSERT_EQ(got.size(), 2u);
    PlayerIntents const& i = got[1].input.intents;
    EXPECT_TRUE(i.jump_pressed);
    EXPECT_TRUE(i.dash_pressed);
    EXPECT_TRUE(i.fire_pressed);
    EXPECT_TRUE(i.reload_pressed);
    PlayerIntents const& other = got[0].input.intents;
    EXPECT_FALSE(other.jump_pressed || other.dash_pressed || other.fire_pressed ||
                 other.reload_pressed);
}

TEST(ReplayReaderInputsTest, AnAuthoredJumpAndFireYieldOnlyThoseTwoIntents) {
    InputTrack track;
    track.input = [](std::int64_t n) {
        AgentAction jump;
        jump.kind = ActionKind::k_jump;
        jump.tick = tickFromNanos(n * k_tick_ns);
        AgentAction fire;
        fire.kind = ActionKind::k_fire;
        fire.tick = jump.tick;
        std::vector<AgentAction> actions;
        if (n == 5) actions = {jump, fire};
        return std::optional<WorldInput>(WorldInput{
            {AgentInput(trackInput(n, 0)), AgentInput(trackInput(n, 1).controls, actions)}});
    };
    ReplayReader reader = highReader(track);
    std::vector<RecordedAgentInput> const got = reader.inputsAt(at(tickTime(5)), hold(0));
    ASSERT_EQ(got.size(), 2u);
    PlayerIntents const& i = got[1].input.intents;
    EXPECT_TRUE(i.jump_pressed);
    EXPECT_TRUE(i.fire_pressed);
    EXPECT_FALSE(i.dash_pressed);
    EXPECT_FALSE(i.reload_pressed);
    EXPECT_FALSE(i.melee_pressed);
    EXPECT_FALSE(i.throw_held);
    EXPECT_FALSE(i.select_slot.has_value());
    EXPECT_EQ(controlsBytes(got[1].input.controls), controlsBytes(trackInput(5, 1).controls));
}

// Agent 1 jumps at tick `edge` only; every other tick of the track is its default.
InputTrack jumpAt(std::int64_t edge, std::int64_t ticks) {
    InputTrack track;
    track.ticks = ticks;
    track.input = [edge](std::int64_t n) {
        PlayerInputState jumper = trackInput(n, 1);
        jumper.intents.jump_pressed = n == edge;
        return std::optional<WorldInput>(
            WorldInput{{AgentInput(trackInput(n, 0)), AgentInput(jumper)}});
    };
    return track;
}

bool jumps(std::vector<RecordedAgentInput> const& got) {
    return got.size() == 2 && got[1].input.intents.jump_pressed;
}

TEST(ReplayReaderInputsTest, AnEdgeIsVisibleOneTickLaterOnlyWithAHold) {
    ReplayReader reader = highReader(jumpAt(10, 30));
    EXPECT_TRUE(jumps(reader.inputsAt(at(tickTime(10)), hold(0))));
    EXPECT_TRUE(jumps(reader.inputsAt(at(tickTime(11)), hold(50))));
    EXPECT_FALSE(jumps(reader.inputsAt(at(tickTime(11)), hold(0))));
}

TEST(ReplayReaderInputsTest, AnEdgeIsHeldInsideTheHoldAndGoneBeyondIt) {
    ReplayReader reader = highReader(jumpAt(10, 30));
    // Hold 50 ms: the edge 40 ms back is inside it, 60 ms back is not.
    std::vector<RecordedAgentInput> const held = reader.inputsAt(at(tickTime(14)), hold(50));
    EXPECT_TRUE(jumps(held));
    ASSERT_EQ(held.size(), 2u);
    EXPECT_FALSE(held[0].input.intents.jump_pressed);
    EXPECT_FALSE(jumps(reader.inputsAt(at(tickTime(16)), hold(50))));
}

TEST(ReplayReaderInputsTest, ALaterEdgeIsNeverVisible) {
    ReplayReader reader = highReader(jumpAt(10, 30));
    for (std::int64_t n = 1; n < 10; ++n) {
        EXPECT_FALSE(jumps(reader.inputsAt(at(tickTime(n)), hold(1000)))) << n;
    }
}

TEST(ReplayReaderInputsTest, AHeldLevelIsNotExtendedByTheHold) {
    InputTrack track;
    track.ticks = 20;
    track.input = [](std::int64_t n) {
        PlayerInputState jetter = trackInput(n, 1);
        jetter.controls.jet_held = n == 10;
        jetter.controls.fire_held = n == 10;
        return std::optional<WorldInput>(
            WorldInput{{AgentInput(trackInput(n, 0)), AgentInput(jetter)}});
    };
    ReplayReader reader = highReader(track);
    std::vector<RecordedAgentInput> const on = reader.inputsAt(at(tickTime(10)), hold(1000));
    ASSERT_EQ(on.size(), 2u);
    EXPECT_TRUE(on[1].input.controls.jet_held);
    std::vector<RecordedAgentInput> const after = reader.inputsAt(at(tickTime(11)), hold(1000));
    ASSERT_EQ(after.size(), 2u);
    EXPECT_FALSE(after[1].input.controls.jet_held);
    EXPECT_FALSE(after[1].input.controls.fire_held);
}

TEST(ReplayReaderInputsTest, ALongFileAnswersAcrossInputKeysAndAfterABackwardsJump) {
    InputTrack track = jumpAt(502, 1200);
    track.key_period = 500;
    ReplayReader reader = highReader(track);
    for (std::int64_t n : {499, 500, 501, 502, 1001, 1100, 10, 499, 501}) {
        expectTick(reader.inputsAt(at(tickTime(n)), hold(0)), n);
    }
    EXPECT_TRUE(jumps(reader.inputsAt(at(tickTime(503)), hold(50))));
    EXPECT_FALSE(jumps(reader.inputsAt(at(tickTime(499)), hold(50))));
}

TEST(ReplayReaderInputsTest, AnAppendedReaderAnswersAsOneBuiltFromAllRecords) {
    std::vector<Record> const all = jumpAt(9, 30).records();
    auto const half = static_cast<std::ptrdiff_t>(all.size() / 2);
    ReplayReader whole(decodedAs(Fidelity::k_high, all));
    ReplayReader grown(Header{Role::k_server, Fidelity::k_high, "flat", 0});
    grown.append(std::vector<Record>(all.begin(), all.begin() + half));
    (void)grown.inputsAt(at(tickTime(3)), hold(50));
    grown.append(std::vector<Record>(all.begin() + half, all.end()));
    for (std::int64_t n = 0; n < 30; ++n) {
        for (std::int64_t h : {0, 50}) {
            std::vector<RecordedAgentInput> const a = whole.inputsAt(at(tickTime(n) + 1), hold(h));
            std::vector<RecordedAgentInput> const b = grown.inputsAt(at(tickTime(n) + 1), hold(h));
            ASSERT_EQ(a.size(), b.size()) << n;
            for (std::size_t k = 0; k < a.size(); ++k) {
                EXPECT_EQ(a[k].agent_id, b[k].agent_id) << n;
                EXPECT_EQ(controlsBytes(a[k].input.controls), controlsBytes(b[k].input.controls))
                    << n;
                EXPECT_EQ(a[k].input.intents.jump_pressed, b[k].input.intents.jump_pressed) << n;
            }
        }
    }
}

TEST(ReplayReaderInputsTest, AfterADropThereIsNoInputBeforeTheFirstInputKeyLeft) {
    // World keys at ticks 0, 4 and 8, input keys at ticks 1, 5 and 9.
    ReplayReader reader = highReader(InputTrack{});
    (void)reader.inputsAt(at(tickTime(6)), hold(0));
    reader.dropBefore(at(tickTime(8)));
    EXPECT_TRUE(reader.inputsAt(at(tickTime(8)), hold(0)).empty());
    for (std::int64_t n = 9; n < 12; ++n) expectTick(reader.inputsAt(at(tickTime(n)), hold(0)), n);
}

TEST(ReplayReaderInputsTest, ACorruptInputDeltaThrows) {
    std::vector<Record> records = InputTrack{}.records();
    for (Record& r : records) {
        if (r.kind == RecordKind::k_input_delta && r.time == at(tickTime(2))) {
            r.payload = {std::byte{1}};
        }
    }
    ReplayReader reader(decodedAs(Fidelity::k_high, records));
    EXPECT_THROW((void)reader.inputsAt(at(tickTime(2)), hold(0)), std::runtime_error);
}

TEST(ReplayReaderInputsTest, ALowHeaderWithInputRecordsAnswersAsAHighOne) {
    std::vector<Record> const records = InputTrack{}.records();
    ReplayReader low(decodedAs(Fidelity::k_low, records));
    for (std::int64_t n = 1; n < 12; ++n) expectTick(low.inputsAt(at(tickTime(n)), hold(0)), n);
}

TEST(ReplayReaderInputsTest, AfterAnInputDecodeThrowItAnswersAsAFreshReader) {
    // Inputs at ticks 1..11 with input keys at ticks 1, 5 and 9; the delta at tick 6 is corrupt.
    std::vector<Record> records = InputTrack{}.records();
    for (Record& r : records) {
        if (r.kind == RecordKind::k_input_delta && r.time == at(tickTime(6))) {
            r.payload = {std::byte{1}};
        }
    }
    ReplayReader used(decodedAs(Fidelity::k_high, records));
    EXPECT_THROW((void)used.inputsAt(at(tickTime(6)), hold(0)), std::runtime_error);
    for (std::int64_t n : {3, 5, 10, 2, 9}) {
        ReplayReader fresh(decodedAs(Fidelity::k_high, records));
        std::vector<RecordedAgentInput> const want = fresh.inputsAt(at(tickTime(n)), hold(0));
        std::vector<RecordedAgentInput> const got = used.inputsAt(at(tickTime(n)), hold(0));
        expectTick(got, n);
        ASSERT_EQ(got.size(), want.size()) << n;
        for (std::size_t k = 0; k < got.size(); ++k) {
            EXPECT_EQ(got[k].agent_id, want[k].agent_id) << n;
            EXPECT_EQ(controlsBytes(got[k].input.controls), controlsBytes(want[k].input.controls))
                << n;
        }
    }
    EXPECT_THROW((void)used.inputsAt(at(tickTime(7)), hold(0)), std::runtime_error);
}

}  // namespace
}  // namespace unbound::replay
