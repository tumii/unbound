/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/reader.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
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
// input and own-controls records mixed in (the reader ignores them).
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
            out.push_back(rec(RecordKind::k_own_controls, timeOf(n), {std::byte{1}}));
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

}  // namespace
}  // namespace unbound::replay
