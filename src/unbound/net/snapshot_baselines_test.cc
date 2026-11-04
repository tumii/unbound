#include "src/unbound/net/snapshot_baselines.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr SnapshotSections k_lean =
    SnapshotSections::k_agents_only | SnapshotSections::k_deployables;

/// \brief A world at tick `tick` (in test ticks) holding agents `ids`, each placed by its id and
///   the tick so two ticks of the same agent differ.
WorldState worldAt(int tick, std::vector<std::uint64_t> const& ids) {
    WorldState w;
    w.tick = tickFromNanos(static_cast<std::int64_t>(tick) * k_test_tick_ns);
    for (std::uint64_t const id : ids) {
        w.agents.push_back(
            makeAgent(100.0 * static_cast<double>(id) + 7.0 * tick, 5000.0 + tick, id));
    }
    return w;
}

std::int64_t tickNs(WorldState const& w) { return toNanos(w.tick); }

std::vector<std::byte> deltaDatagram(WorldState const& base, SnapshotSections base_sections,
                                     WorldState const& target, SnapshotSections target_sections,
                                     std::uint64_t actions_received) {
    return encodeDeltaSnapshot(tickNs(base),
                               encodeRecordDelta(snapshotRecords(base, base_sections),
                                                 snapshotRecords(target, target_sections)),
                               actions_received);
}

/// \brief Expects `got` to be `want` with `sections` and `actions_received`: same signature and
///   the same bytes when re-serialized with those sections.
void expectDecodedAs(std::optional<ReceivedSnapshot> const& got, WorldState const& want,
                     SnapshotSections sections, std::uint64_t actions_received) {
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(worldSignature(got->world), worldSignature(want));
    EXPECT_EQ(serializeWorldState(got->world, sections), serializeWorldState(want, sections));
    EXPECT_EQ(got->sections, sections);
    EXPECT_EQ(got->actions_received, actions_received);
}

class RawDecodeTest : public ::testing::TestWithParam<SnapshotSections> {};

TEST_P(RawDecodeTest, GivesTheWorldSectionsAndMarkerAndRemembersNothing) {
    SnapshotSections const sections = GetParam();
    WorldState const w = worldAt(10, {1, 2});
    SnapshotBaselines baselines;
    std::optional<ReceivedSnapshot> const got = baselines.decode(encodeSnapshot(w, sections, 42));
    expectDecodedAs(got, w, sections, 42);
    EXPECT_EQ(baselines.size(), 0U);
}

INSTANTIATE_TEST_SUITE_P(FullAndLean, RawDecodeTest,
                         ::testing::Values(SnapshotSections::k_full, k_lean));

struct DeltaCase {
    SnapshotSections base_sections;
    SnapshotSections target_sections;
    std::vector<std::uint64_t> base_ids;
    std::vector<std::uint64_t> target_ids;
};

class DeltaRoundTripTest : public ::testing::TestWithParam<DeltaCase> {};

TEST_P(DeltaRoundTripTest, RememberedBaseRebuildsTheTarget) {
    DeltaCase const& c = GetParam();
    WorldState const w0 = worldAt(10, c.base_ids);
    WorldState const w1 = worldAt(15, c.target_ids);
    SnapshotBaselines baselines;
    baselines.remember({w0, c.base_sections, 3});
    std::size_t const before = baselines.size();
    std::optional<ReceivedSnapshot> const got =
        baselines.decode(deltaDatagram(w0, c.base_sections, w1, c.target_sections, 77));
    expectDecodedAs(got, w1, c.target_sections, 77);
    EXPECT_EQ(baselines.size(), before) << "decode must remember nothing";
}

INSTANTIATE_TEST_SUITE_P(
    Classes, DeltaRoundTripTest,
    ::testing::Values(
        DeltaCase{SnapshotSections::k_full, SnapshotSections::k_full, {1, 2}, {1, 2}},
        DeltaCase{k_lean, SnapshotSections::k_full, {1, 2}, {1, 2}},
        DeltaCase{SnapshotSections::k_full, k_lean, {1, 2}, {1, 2}},
        DeltaCase{SnapshotSections::k_full, SnapshotSections::k_full, {1, 2}, {1, 2, 3}},
        DeltaCase{SnapshotSections::k_full, SnapshotSections::k_full, {1, 2, 3}, {1, 3}}));

TEST(SnapshotBaselinesTest, RememberingADecodedRawSnapshotMakesItABase) {
    WorldState const w0 = worldAt(10, {1, 2});
    WorldState const w1 = worldAt(15, {1, 2});
    SnapshotBaselines baselines;
    std::optional<ReceivedSnapshot> const raw = baselines.decode(encodeSnapshot(w0, k_lean, 5));
    ASSERT_TRUE(raw.has_value());
    baselines.remember(*raw);
    EXPECT_EQ(baselines.size(), 1U);
    expectDecodedAs(baselines.decode(deltaDatagram(w0, k_lean, w1, SnapshotSections::k_full, 6)),
                    w1, SnapshotSections::k_full, 6);
}

TEST(SnapshotBaselinesTest, DeltaAgainstAnUnknownTickIsNullopt) {
    WorldState const w0 = worldAt(10, {1});
    WorldState const other = worldAt(11, {1});
    WorldState const w1 = worldAt(15, {1});
    SnapshotBaselines baselines;
    EXPECT_FALSE(baselines.decode(deltaDatagram(w0, k_lean, w1, k_lean, 1)).has_value());
    baselines.remember({other, k_lean, 1});
    EXPECT_FALSE(baselines.decode(deltaDatagram(w0, k_lean, w1, k_lean, 1)).has_value());
}

TEST(SnapshotBaselinesTest, BeyondCapacityTheLowestTickIsDropped) {
    SnapshotBaselines baselines;
    int const count = static_cast<int>(SnapshotBaselines::k_capacity) + 1;
    for (int t = 1; t <= count; ++t) baselines.remember({worldAt(t, {1}), k_lean, 0});
    EXPECT_EQ(baselines.size(), SnapshotBaselines::k_capacity);
    WorldState const target = worldAt(count + 5, {1});
    EXPECT_FALSE(
        baselines.decode(deltaDatagram(worldAt(1, {1}), k_lean, target, k_lean, 0)).has_value());
    expectDecodedAs(baselines.decode(deltaDatagram(worldAt(2, {1}), k_lean, target, k_lean, 0)),
                    target, k_lean, 0);
}

TEST(SnapshotBaselinesTest, RememberingATickAgainReplacesItsBaseline) {
    WorldState const first = worldAt(10, {1, 2});
    WorldState second = worldAt(10, {1, 2, 3});  // same tick, other content
    WorldState const target = worldAt(15, {1, 2, 3});
    SnapshotBaselines baselines;
    baselines.remember({first, SnapshotSections::k_full, 0});
    baselines.remember({second, k_lean, 0});
    EXPECT_EQ(baselines.size(), 1U);
    expectDecodedAs(baselines.decode(deltaDatagram(second, k_lean, target, k_lean, 0)), target,
                    k_lean, 0);
}

TEST(SnapshotBaselinesTest, ClearForgetsEveryBaseline) {
    SnapshotBaselines baselines;
    for (int t = 1; t <= 3; ++t) baselines.remember({worldAt(t, {1}), k_lean, 0});
    baselines.clear();
    EXPECT_EQ(baselines.size(), 0U);
    WorldState const target = worldAt(9, {1});
    for (int t = 1; t <= 3; ++t) {
        EXPECT_FALSE(baselines.decode(deltaDatagram(worldAt(t, {1}), k_lean, target, k_lean, 0))
                         .has_value());
    }
}

TEST(SnapshotBaselinesTest, ThrowsOnADatagramOfAnotherType) {
    SnapshotBaselines const baselines;
    EXPECT_THROW((void)baselines.decode(encodeSnapshotAck(10)), std::runtime_error);
}

TEST(SnapshotBaselinesTest, ThrowsOnAnEmptyDatagram) {
    SnapshotBaselines const baselines;
    EXPECT_THROW((void)baselines.decode({}), std::runtime_error);
}

TEST(SnapshotBaselinesTest, ThrowsOnACutShortDeltaHeader) {
    SnapshotBaselines const baselines;
    std::vector<std::byte> dg = encodeDeltaSnapshot(10, {}, 0);
    dg.resize(4);
    EXPECT_THROW((void)baselines.decode(dg), std::runtime_error);
}

TEST(SnapshotBaselinesTest, ThrowsOnACutShortDelta) {
    WorldState const w0 = worldAt(10, {1, 2});
    WorldState const w1 = worldAt(15, {1, 2});
    SnapshotBaselines baselines;
    baselines.remember({w0, k_lean, 0});
    std::vector<std::byte> dg = deltaDatagram(w0, k_lean, w1, k_lean, 0);
    dg.pop_back();
    EXPECT_THROW((void)baselines.decode(dg), std::runtime_error);
}

TEST(SnapshotBaselinesTest, ThrowsOnACutShortRawWorld) {
    SnapshotBaselines const baselines;
    std::vector<std::byte> dg = encodeSnapshot(worldAt(10, {1, 2}), k_lean, 0);
    dg.resize(dg.size() - 5);
    EXPECT_THROW((void)baselines.decode(dg), std::runtime_error);
}

}  // namespace
}  // namespace unbound
