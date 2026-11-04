#include "tests/stress/traffic_tally.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <optional>
#include <random>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/sync/varint.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

std::size_t idx(RecordSection s) { return static_cast<std::size_t>(s); }

std::size_t varintLen(std::uint64_t v) {
    std::vector<std::byte> out;
    appendVarint(out, v);
    return out.size();
}

std::vector<std::byte> bytes(std::size_t n, std::uint8_t seed) {
    std::vector<std::byte> b(n);
    for (std::size_t i = 0; i < n; ++i) b[i] = static_cast<std::byte>(seed + i * 7);
    return b;
}

// A records value with a few records in several sections, keys spanning varint lengths.
SnapshotRecords sample() {
    SnapshotRecords r;
    r.head = bytes(12, 1);
    r.tail = bytes(5, 2);
    r.sections[idx(RecordSection::k_agents)] = {{1, bytes(40, 3)}, {200, bytes(40, 4)}};
    r.sections[idx(RecordSection::k_projectiles)] = {{5, bytes(20, 5)}, {6, bytes(20, 6)}};
    r.sections[idx(RecordSection::k_flags)] = {{300000, bytes(8, 7)}};
    return r;
}

void expectPartsSumToDelta(SnapshotRecords const& base, SnapshotRecords const& target) {
    auto const parts = deltaPartBytes(base, target);
    std::size_t const sum = std::accumulate(parts.begin(), parts.end(), std::size_t{0});
    EXPECT_EQ(sum, encodeRecordDelta(base, target, AgentEntryCoding::k_fields).size());
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        auto const entries = deltaEntryBytes(base, target, static_cast<RecordSection>(s));
        EXPECT_EQ(entries.size(), target.sections[s].size());
        std::size_t const entry_sum =
            std::accumulate(entries.begin(), entries.end(), std::size_t{0});
        EXPECT_EQ(varintLen(target.sections[s].size()) + entry_sum, parts[1 + s])
            << "section " << s;
    }
}

// --- snapshotKind ---

TEST(SnapshotKind, FourDecodedCombinations) {
    EXPECT_EQ(snapshotKind(MessageType::k_snapshot, SnapshotSections::k_full),
              SnapshotKind::k_raw_full);
    EXPECT_EQ(snapshotKind(MessageType::k_snapshot, SnapshotSections::k_projectiles),
              SnapshotKind::k_raw_lean);
    EXPECT_EQ(snapshotKind(MessageType::k_delta_snapshot, SnapshotSections::k_full),
              SnapshotKind::k_delta_full);
    EXPECT_EQ(snapshotKind(MessageType::k_delta_snapshot, SnapshotSections::k_projectiles),
              SnapshotKind::k_delta_lean);
}

TEST(SnapshotKind, ExtraFlagsWithFullStillFull) {
    SnapshotSections const s = SnapshotSections::k_full | SnapshotSections::k_per_viewer |
                               SnapshotSections::k_expiry_ticks;
    EXPECT_EQ(snapshotKind(MessageType::k_snapshot, s), SnapshotKind::k_raw_full);
    EXPECT_EQ(snapshotKind(MessageType::k_delta_snapshot, s), SnapshotKind::k_delta_full);
}

TEST(SnapshotKind, ProjectilesAloneIsLean) {
    EXPECT_EQ(snapshotKind(MessageType::k_delta_snapshot,
                           SnapshotSections::k_projectiles | SnapshotSections::k_per_viewer),
              SnapshotKind::k_delta_lean);
}

TEST(SnapshotKind, UndecodedIsUndecoded) {
    EXPECT_EQ(snapshotKind(MessageType::k_snapshot, std::nullopt), SnapshotKind::k_undecoded);
    EXPECT_EQ(snapshotKind(MessageType::k_delta_snapshot, std::nullopt), SnapshotKind::k_undecoded);
}

TEST(SnapshotKind, PartWithABaseIsPartDelta) {
    EXPECT_EQ(snapshotKind(MessageType::k_snapshot_part, std::nullopt, true),
              SnapshotKind::k_part_delta);
}

TEST(SnapshotKind, PartWithoutABaseIsPartEmptyBase) {
    EXPECT_EQ(snapshotKind(MessageType::k_snapshot_part, std::nullopt, false),
              SnapshotKind::k_part_empty_base);
}

TEST(SnapshotKind, PartKindIgnoresSections) {
    for (std::optional<SnapshotSections> const s :
         {std::optional<SnapshotSections>{}, std::optional{SnapshotSections::k_full},
          std::optional{SnapshotSections::k_projectiles}}) {
        EXPECT_EQ(snapshotKind(MessageType::k_snapshot_part, s, true), SnapshotKind::k_part_delta);
        EXPECT_EQ(snapshotKind(MessageType::k_snapshot_part, s, false),
                  SnapshotKind::k_part_empty_base);
    }
}

// --- TrafficTally::merge ---

TrafficTally filledTally(std::int64_t k) {
    TrafficTally t;
    t.by_type[4] = {k, 100 * k};
    t.inner_by_type[9] = {2 * k, 10 * k};
    t.snapshot_sizes[1] = {static_cast<std::size_t>(k), static_cast<std::size_t>(k + 1)};
    t.snapshot_datagrams[1] = 3 * k;
    t.snapshots_applied = 5 * k;
    t.max_snapshot_gap_ms = 10.0 * static_cast<double>(k);
    t.delta_part_bytes[2] = 7 * k;
    t.owner_entry_count = k;
    t.owner_entry_bytes = 11 * k;
    t.public_entry_count = 2 * k;
    t.public_entry_bytes = 13 * k;
    return t;
}

TEST(TrafficTally, MergeAddsCountsAndBytes) {
    TrafficTally a = filledTally(1);
    a.merge(filledTally(2));
    EXPECT_EQ(a.by_type[4].messages, 3);
    EXPECT_EQ(a.by_type[4].bytes, 300);
    EXPECT_EQ(a.inner_by_type[9].messages, 6);
    EXPECT_EQ(a.inner_by_type[9].bytes, 30);
    EXPECT_EQ(a.snapshot_datagrams[1], 9);
    EXPECT_EQ(a.snapshots_applied, 15);
    EXPECT_EQ(a.delta_part_bytes[2], 21);
    EXPECT_EQ(a.owner_entry_count, 3);
    EXPECT_EQ(a.owner_entry_bytes, 33);
    EXPECT_EQ(a.public_entry_count, 6);
    EXPECT_EQ(a.public_entry_bytes, 39);
}

TEST(TrafficTally, MergeAppendsSizeVectors) {
    TrafficTally a = filledTally(1);
    a.merge(filledTally(5));
    EXPECT_EQ(a.snapshot_sizes[1], (std::vector<std::size_t>{1, 2, 5, 6}));
}

TEST(TrafficTally, MergeAppendsPartsPerTickAndAddsPartialApplied) {
    TrafficTally a;
    a.parts_per_tick = {1, 3};
    a.partial_applied = 2;
    TrafficTally b;
    b.parts_per_tick = {2};
    b.partial_applied = 5;
    a.merge(b);
    EXPECT_EQ(a.parts_per_tick, (std::vector<std::size_t>{1, 3, 2}));
    EXPECT_EQ(a.partial_applied, 7);
    a.merge(TrafficTally{});
    EXPECT_EQ(a.parts_per_tick, (std::vector<std::size_t>{1, 3, 2}));
    EXPECT_EQ(a.partial_applied, 7);
}

TEST(TrafficTally, MergeKeepsLargerGap) {
    TrafficTally a = filledTally(3);
    a.merge(filledTally(1));
    EXPECT_EQ(a.max_snapshot_gap_ms, 30.0);
    TrafficTally b = filledTally(1);
    b.merge(filledTally(3));
    EXPECT_EQ(b.max_snapshot_gap_ms, 30.0);
}

TEST(TrafficTally, MergeEmptyChangesNothing) {
    TrafficTally a = filledTally(4);
    a.merge(TrafficTally{});
    TrafficTally const ref = filledTally(4);
    for (std::size_t i = 0; i < 256; ++i) {
        EXPECT_EQ(a.by_type[i].messages, ref.by_type[i].messages);
        EXPECT_EQ(a.by_type[i].bytes, ref.by_type[i].bytes);
        EXPECT_EQ(a.inner_by_type[i].messages, ref.inner_by_type[i].messages);
        EXPECT_EQ(a.inner_by_type[i].bytes, ref.inner_by_type[i].bytes);
    }
    EXPECT_EQ(a.snapshot_sizes, ref.snapshot_sizes);
    EXPECT_EQ(a.snapshot_datagrams, ref.snapshot_datagrams);
    EXPECT_EQ(a.snapshots_applied, ref.snapshots_applied);
    EXPECT_EQ(a.max_snapshot_gap_ms, ref.max_snapshot_gap_ms);
    EXPECT_EQ(a.delta_part_bytes, ref.delta_part_bytes);
    EXPECT_EQ(a.owner_entry_count, ref.owner_entry_count);
    EXPECT_EQ(a.owner_entry_bytes, ref.owner_entry_bytes);
    EXPECT_EQ(a.public_entry_count, ref.public_entry_count);
    EXPECT_EQ(a.public_entry_bytes, ref.public_entry_bytes);
}

// --- deltaPartBytes / deltaEntryBytes ---

TEST(DeltaPartBytes, EmptyRecordsSumToDelta) {
    expectPartsSumToDelta(SnapshotRecords{}, SnapshotRecords{});
    expectPartsSumToDelta(SnapshotRecords{}, sample());
}

TEST(DeltaPartBytes, EqualRecordsCostKeyPlusOne) {
    SnapshotRecords const r = sample();
    expectPartsSumToDelta(r, r);
    auto const parts = deltaPartBytes(r, r);
    EXPECT_EQ(parts[0], 1u);
    EXPECT_EQ(parts[k_record_section_count + 1], 1u);
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        std::size_t expected = varintLen(r.sections[s].size());
        for (SnapshotRecord const& rec : r.sections[s]) expected += varintLen(rec.key) + 1;
        EXPECT_EQ(parts[1 + s], expected) << "section " << s;
        auto const entries = deltaEntryBytes(r, r, static_cast<RecordSection>(s));
        for (std::size_t e = 0; e < entries.size(); ++e) {
            EXPECT_EQ(entries[e], varintLen(r.sections[s][e].key) + 1);
        }
    }
}

TEST(DeltaPartBytes, OneChangedAgentChangesOnlyThatEntry) {
    SnapshotRecords const base = sample();
    SnapshotRecords target = base;
    target.sections[idx(RecordSection::k_agents)][1].bytes[3] ^= std::byte{0x5A};
    expectPartsSumToDelta(base, target);
    auto const same = deltaPartBytes(base, base);
    auto const changed = deltaPartBytes(base, target);
    for (std::size_t p = 0; p < same.size(); ++p) {
        if (p == 1 + idx(RecordSection::k_agents)) {
            EXPECT_NE(changed[p], same[p]);
        } else {
            EXPECT_EQ(changed[p], same[p]) << "part " << p;
        }
    }
    auto const same_e = deltaEntryBytes(base, base, RecordSection::k_agents);
    auto const changed_e = deltaEntryBytes(base, target, RecordSection::k_agents);
    ASSERT_EQ(changed_e.size(), 2u);
    EXPECT_EQ(changed_e[0], same_e[0]);
    EXPECT_NE(changed_e[1], same_e[1]);
}

TEST(DeltaPartBytes, AddedAndRemovedProjectilesSumToDelta) {
    SnapshotRecords const base = sample();
    SnapshotRecords target = base;
    auto& proj = target.sections[idx(RecordSection::k_projectiles)];
    proj.erase(proj.begin());
    proj.push_back({77, bytes(20, 9)});
    expectPartsSumToDelta(base, target);
}

TEST(DeltaPartBytes, HeadChangeSumsToDeltaAndTouchesOnlyHead) {
    SnapshotRecords const base = sample();
    SnapshotRecords target = base;
    target.head[0] ^= std::byte{0xFF};
    expectPartsSumToDelta(base, target);
    auto const same = deltaPartBytes(base, base);
    auto const changed = deltaPartBytes(base, target);
    EXPECT_NE(changed[0], same[0]);
    for (std::size_t p = 1; p < same.size(); ++p) EXPECT_EQ(changed[p], same[p]) << p;
}

TEST(DeltaPartBytes, TailChangeSumsToDeltaAndTouchesOnlyTail) {
    SnapshotRecords const base = sample();
    SnapshotRecords target = base;
    target.tail.push_back(std::byte{0x42});
    expectPartsSumToDelta(base, target);
    auto const same = deltaPartBytes(base, base);
    auto const changed = deltaPartBytes(base, target);
    EXPECT_NE(changed[k_record_section_count + 1], same[k_record_section_count + 1]);
    for (std::size_t p = 0; p <= k_record_section_count; ++p) EXPECT_EQ(changed[p], same[p]) << p;
}

TEST(DeltaEntryBytes, EntryWithoutBaseCostsMoreThanAgainstEqualBase) {
    SnapshotRecords const target = sample();
    SnapshotRecords base_without = target;
    base_without.sections[idx(RecordSection::k_agents)].clear();
    auto const with = deltaEntryBytes(target, target, RecordSection::k_agents);
    auto const without = deltaEntryBytes(base_without, target, RecordSection::k_agents);
    ASSERT_EQ(with.size(), without.size());
    for (std::size_t e = 0; e < with.size(); ++e) EXPECT_GT(without[e], with[e]) << e;
}

// --- deltaPartBytes / deltaEntryBytes on stepped per-viewer records (k_fields) ---

constexpr SnapshotSections k_pv = SnapshotSections::k_full | SnapshotSections::k_per_viewer;
constexpr std::uint64_t k_viewer = 2;

WorldInput movingJetting(WorldState const& w, int t) {
    WorldInput in;
    for (std::size_t i = 0; i < w.agents.size(); ++i) {
        PlayerInputState pi = botInput(t);
        pi.controls.jet_held = true;
        in.agent_inputs.push_back(pi);
    }
    return in;
}

/// \brief Two stepped three-agent worlds five ticks apart, every agent moving and jetting.
std::pair<WorldState, WorldState> steppedWorlds() {
    GameMap const map = makeFlatMap();
    WorldState w;
    for (std::uint64_t id = 1; id <= 3; ++id) {
        w.agents.push_back(makeAgent(1500.0 * static_cast<double>(id), 3000.0, id));
    }
    for (int t = 1; t <= 3; ++t) w = stepWorld(w, movingJetting(w, t), map);
    WorldState const base = w;
    for (int t = 4; t <= 8; ++t) w = stepWorld(w, movingJetting(w, t), map);
    return {base, w};
}

SnapshotRecords viewerRecords(WorldState const& w) {
    return snapshotRecords(w, k_pv, nullptr, k_viewer);
}

TEST(DeltaPartBytesFields, SteppedRecordsPartsAndEntriesSumToTheFieldDelta) {
    auto const [w0, w1] = steppedWorlds();
    SnapshotRecords const base = viewerRecords(w0);
    SnapshotRecords const target = viewerRecords(w1);
    ASSERT_NE(base.sections[idx(RecordSection::k_agents)],
              target.sections[idx(RecordSection::k_agents)]);
    expectPartsSumToDelta(base, target);
}

TEST(DeltaEntryBytesFields, AgentEntryEqualToItsBaseCostsKeyPlusOne) {
    auto const [w0, w1] = steppedWorlds();
    SnapshotRecords const base = viewerRecords(w0);
    SnapshotRecords target = viewerRecords(w1);
    auto& agents = target.sections[idx(RecordSection::k_agents)];
    ASSERT_FALSE(agents.empty());
    std::uint64_t const key = agents[0].key;
    for (SnapshotRecord const& b : base.sections[idx(RecordSection::k_agents)]) {
        if (b.key == key) {
            agents[0].bytes = b.bytes;
            break;
        }
    }
    auto const entries = deltaEntryBytes(base, target, RecordSection::k_agents);
    ASSERT_EQ(entries.size(), agents.size());
    EXPECT_EQ(entries[0], varintLen(key) + 1);
    expectPartsSumToDelta(base, target);
}

TEST(DeltaPartBytesFields, ChangingOnlyAProjectileChangesOnlyTheProjectilePart) {
    auto const [w0, w1] = steppedWorlds();
    SnapshotRecords base = viewerRecords(w0);
    SnapshotRecords target = viewerRecords(w1);
    SnapshotRecord const shot{9001, bytes(20, 11)};
    base.sections[idx(RecordSection::k_projectiles)].push_back(shot);
    target.sections[idx(RecordSection::k_projectiles)].push_back(shot);
    SnapshotRecords changed = target;
    changed.sections[idx(RecordSection::k_projectiles)].back().bytes[4] ^= std::byte{0x33};
    expectPartsSumToDelta(base, changed);
    auto const before = deltaPartBytes(base, target);
    auto const after = deltaPartBytes(base, changed);
    std::size_t const proj = 1 + idx(RecordSection::k_projectiles);
    EXPECT_NE(after[proj], before[proj]);
    for (std::size_t p = 0; p < before.size(); ++p) {
        if (p != proj) EXPECT_EQ(after[p], before[p]) << "part " << p;
    }
}

TEST(DeltaPartBytesFields, ChangingOnlyTheTargetTickTouchesAtMostHeadAndAgents) {
    auto const [w0, w1] = steppedWorlds();
    WorldState later = w1;
    later.tick = tickFromNanos(toNanos(w1.tick) + k_test_tick_ns);
    SnapshotRecords const base = viewerRecords(w0);
    SnapshotRecords const target = viewerRecords(w1);
    SnapshotRecords const shifted = viewerRecords(later);
    ASSERT_NE(target.head, shifted.head);
    expectPartsSumToDelta(base, shifted);
    auto const before = deltaPartBytes(base, target);
    auto const after = deltaPartBytes(base, shifted);
    std::size_t const agents = 1 + idx(RecordSection::k_agents);
    for (std::size_t p = 0; p < before.size(); ++p) {
        if (p != 0 && p != agents) EXPECT_EQ(after[p], before[p]) << "part " << p;
    }
}

// --- nearestRankPercentile ---

TEST(NearestRankPercentile, EmptyIsZero) { EXPECT_EQ(nearestRankPercentile({}, 0.5), 0u); }

TEST(NearestRankPercentile, SingleValueForEveryQ) {
    EXPECT_EQ(nearestRankPercentile({5}, 0.0), 5u);
    EXPECT_EQ(nearestRankPercentile({5}, 0.5), 5u);
    EXPECT_EQ(nearestRankPercentile({5}, 1.0), 5u);
}

std::vector<std::size_t> oneToHundred() {
    std::vector<std::size_t> v(100);
    std::iota(v.begin(), v.end(), std::size_t{1});
    return v;
}

TEST(NearestRankPercentile, OneToHundred) {
    auto const v = oneToHundred();
    EXPECT_EQ(nearestRankPercentile(v, 0.0), 1u);
    EXPECT_EQ(nearestRankPercentile(v, 0.5), 50u);
    EXPECT_EQ(nearestRankPercentile(v, 0.95), 95u);
    EXPECT_EQ(nearestRankPercentile(v, 1.0), 100u);
}

TEST(NearestRankPercentile, UnsortedInputSameResult) {
    auto v = oneToHundred();
    std::shuffle(v.begin(), v.end(), std::mt19937{7});
    EXPECT_EQ(nearestRankPercentile(v, 0.5), 50u);
    EXPECT_EQ(nearestRankPercentile(v, 0.95), 95u);
    EXPECT_EQ(nearestRankPercentile(v, 1.0), 100u);
}

}  // namespace
}  // namespace unbound
