/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/record_delta_oracle.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using Parts = std::vector<Bytes>;
using S = SnapshotSections;

constexpr S k_lean = S::k_agents_only | S::k_deployables;
constexpr S k_wire = S::k_per_viewer | S::k_expiry_ticks;
constexpr AgentEntryCoding k_codings[] = {AgentEntryCoding::k_bytes, AgentEntryCoding::k_fields};
constexpr std::size_t k_wire_limit = 1164;
constexpr std::size_t k_small_limit = 300;

std::vector<SnapshotRecord>& section(SnapshotRecords& r, RecordSection s) {
    return r.sections[static_cast<std::size_t>(s)];
}
std::vector<SnapshotRecord> const& section(SnapshotRecords const& r, RecordSection s) {
    return r.sections[static_cast<std::size_t>(s)];
}

std::size_t movingEntries(SnapshotRecords const& r) {
    return section(r, RecordSection::k_agents).size() +
           section(r, RecordSection::k_projectiles).size() +
           section(r, RecordSection::k_explosions).size();
}

std::size_t allEntries(SnapshotRecords const& r) {
    std::size_t n = 0;
    for (auto const& s : r.sections) n += s.size();
    return n;
}

/// `r` with frame entries (two deployables, a flag, a rubber patch) and one projectile and one
/// explosion appended, so every section is present.
SnapshotRecords withEverySection(SnapshotRecords r) {
    section(r, RecordSection::k_deployables).push_back({901, Bytes(40, std::byte{0x55})});
    section(r, RecordSection::k_deployables).push_back({902, Bytes(41, std::byte{0x56})});
    section(r, RecordSection::k_flags).push_back({0, Bytes(10, std::byte{0x66})});
    section(r, RecordSection::k_rubber_patches).push_back({0, Bytes(8, std::byte{0x77})});
    section(r, RecordSection::k_projectiles).push_back({1ULL << 40, Bytes(30, std::byte{0x33})});
    section(r, RecordSection::k_explosions).push_back({3, Bytes(20, std::byte{0x44})});
    return r;
}

/// `agents` agents stepped to tick 20, recorded per viewer (owner 1) with expiry ticks at ticks
/// 15 and 20 under `m`.
struct Stepped {
    SnapshotRecords at15;
    SnapshotRecords at20;
};

Stepped stepped(std::size_t agents, S m) {
    GameMap const map = makeFlatMap();
    WorldState w;
    for (std::size_t i = 0; i < agents; ++i) {
        w.agents.push_back(makeAgent(static_cast<double>(i) * 1500.0,
                                     3000.0 + static_cast<double>(i % 4) * 500.0, i + 1));
    }
    Stepped out;
    for (int t = 1; t <= 20; ++t) {
        WorldInput in;
        for (std::size_t i = 0; i < agents; ++i) {
            in.agent_inputs.push_back(i % 2 == 0 ? egoInput(t) : botInput(t));
        }
        w = stepWorld(w, in, map);
        if (t == 15) out.at15 = snapshotRecords(w, m | k_wire, nullptr, 1);
    }
    out.at20 = snapshotRecords(w, m | k_wire, nullptr, 1);
    return out;
}

std::vector<SnapshotRecords> decodeAll(SnapshotRecords const& base, Parts const& parts,
                                       AgentEntryCoding c) {
    std::vector<SnapshotRecords> out;
    for (Bytes const& p : parts) out.push_back(decodeRecordDelta(base, p, c));
    return out;
}

/// Every relation of the parts contract for one (base, target, coding, limit).
void expectPartsContract(SnapshotRecords const& base, SnapshotRecords const& target,
                         AgentEntryCoding c, std::size_t limit) {
    Parts const parts = encodeRecordDeltaParts(base, target, c, limit);
    ASSERT_GE(parts.size(), 1U);
    std::vector<SnapshotRecords> const decoded = decodeAll(base, parts, c);

    EXPECT_EQ(joinRecordParts(decoded), target) << "joined in index order";
    for (std::size_t i = 0; i < decoded.size(); ++i) {
        SCOPED_TRACE(i);
        SnapshotRecords const& s = decoded[i];
        EXPECT_EQ(parts[i], encodeRecordDelta(base, s, c)) << "a part is a record delta of its own";
        EXPECT_EQ(s.head, target.head);
        if (i == 0) {
            EXPECT_EQ(s.tail, target.tail);
            for (RecordSection f : {RecordSection::k_deployables, RecordSection::k_flags,
                                    RecordSection::k_rubber_patches}) {
                EXPECT_EQ(section(s, f), section(target, f));
            }
        } else {
            EXPECT_TRUE(s.tail.empty());
            EXPECT_GE(allEntries(s), 1U);
            EXPECT_EQ(allEntries(s), movingEntries(s)) << "frame entries only in part 0";
        }
        if (parts[i].size() > limit) {
            bool const lone_entry = allEntries(s) == 1;
            SnapshotRecords frame = s;
            section(frame, RecordSection::k_agents).clear();
            section(frame, RecordSection::k_projectiles).clear();
            section(frame, RecordSection::k_explosions).clear();
            bool const frame_alone_exceeds =
                i == 0 && movingEntries(s) == 0 && encodeRecordDelta(base, frame, c).size() > limit;
            EXPECT_TRUE(lone_entry || frame_alone_exceeds)
                << "part of " << parts[i].size() << " bytes over " << limit;
        }
    }
}

struct PartsCase {
    std::size_t agents;
    S m;
};

class RecordDeltaPartsTest : public ::testing::TestWithParam<PartsCase> {};

TEST_P(RecordDeltaPartsTest, PartsDecodeAloneAndJoinToTheTarget) {
    PartsCase const& pc = GetParam();
    Stepped const st = stepped(pc.agents, pc.m);
    SnapshotRecords const target = withEverySection(st.at20);
    for (AgentEntryCoding c : k_codings) {
        for (std::size_t limit : {k_wire_limit, k_small_limit}) {
            SCOPED_TRACE(testing::Message()
                         << "coding " << static_cast<int>(c) << " limit " << limit);
            {
                SCOPED_TRACE("five ticks earlier");
                expectPartsContract(withEverySection(st.at15), target, c, limit);
                expectPartsContract(st.at15, st.at20, c, limit);
            }
            {
                SCOPED_TRACE("same tick");
                expectPartsContract(target, target, c, limit);
            }
            {
                SCOPED_TRACE("empty base");
                expectPartsContract(SnapshotRecords{}, target, c, limit);
            }
        }
    }
}

INSTANTIATE_TEST_SUITE_P(AgentsAndKinds, RecordDeltaPartsTest,
                         ::testing::Values(PartsCase{4, k_lean}, PartsCase{4, S::k_full},
                                           PartsCase{16, k_lean}, PartsCase{16, S::k_full},
                                           PartsCase{64, k_lean}, PartsCase{64, S::k_full}),
                         [](::testing::TestParamInfo<PartsCase> const& info) {
                             return std::to_string(info.param.agents) +
                                    (info.param.m == k_lean ? "Lean" : "Full");
                         });

TEST(RecordDeltaPartsTest, SixtyFourAgentsAgainstEmptyRecordsNeedSeveralSmallParts) {
    Stepped const st = stepped(64, S::k_full);
    EXPECT_GT(encodeRecordDeltaParts(SnapshotRecords{}, st.at20, AgentEntryCoding::k_fields,
                                     k_small_limit)
                  .size(),
              1U);
}

TEST(RecordDeltaPartsTest, ATargetWithNoMovingEntriesIsOnePart) {
    Stepped const st = stepped(4, k_lean);
    SnapshotRecords target = withEverySection(st.at20);
    section(target, RecordSection::k_agents).clear();
    section(target, RecordSection::k_projectiles).clear();
    section(target, RecordSection::k_explosions).clear();
    for (AgentEntryCoding c : k_codings) {
        for (std::size_t limit : {std::size_t{1}, k_small_limit, k_wire_limit}) {
            Parts const parts = encodeRecordDeltaParts(st.at15, target, c, limit);
            ASSERT_EQ(parts.size(), 1U) << limit;
            EXPECT_EQ(decodeRecordDelta(st.at15, parts[0], c), target);
        }
    }
    Parts const empty = encodeRecordDeltaParts(SnapshotRecords{}, SnapshotRecords{},
                                               AgentEntryCoding::k_fields, k_small_limit);
    ASSERT_EQ(empty.size(), 1U);
    EXPECT_EQ(decodeRecordDelta(SnapshotRecords{}, empty[0], AgentEntryCoding::k_fields),
              SnapshotRecords{});
}

TEST(RecordDeltaPartsTest, ALimitBelowTheFrameGivesAFramePartAndOnePartPerEntry) {
    Stepped const st = stepped(4, k_lean);
    SnapshotRecords const target = withEverySection(st.at20);
    for (AgentEntryCoding c : k_codings) {
        Parts const parts = encodeRecordDeltaParts(SnapshotRecords{}, target, c, 1);
        ASSERT_EQ(parts.size(), 1 + movingEntries(target));
        std::vector<SnapshotRecords> const decoded = decodeAll(SnapshotRecords{}, parts, c);
        EXPECT_EQ(movingEntries(decoded[0]), 0U);
        for (std::size_t i = 1; i < decoded.size(); ++i) EXPECT_EQ(allEntries(decoded[i]), 1U);
        EXPECT_EQ(joinRecordParts(decoded), target);
    }
}

/// Hand-made records: a short head and two agents, the second `n` bytes long.
SnapshotRecords twoAgents(std::size_t n) {
    SnapshotRecords r;
    r.head = Bytes(4, std::byte{0xA1});
    section(r, RecordSection::k_agents) = {{7, Bytes(100, std::byte{0x11})},
                                           {8, Bytes(n, std::byte{0x22})}};
    return r;
}

TEST(RecordDeltaPartsTest, EntriesFillingAPartExactlyOpenNoEmptyPart) {
    for (AgentEntryCoding c : k_codings) {
        std::size_t exact = 0;
        for (std::size_t n = 1; n < k_small_limit && exact == 0; ++n) {
            if (encodeRecordDelta(SnapshotRecords{}, twoAgents(n), c).size() == k_small_limit)
                exact = n;
        }
        ASSERT_NE(exact, 0U) << "no length fills the part exactly";
        Parts const fits =
            encodeRecordDeltaParts(SnapshotRecords{}, twoAgents(exact), c, k_small_limit);
        ASSERT_EQ(fits.size(), 1U);
        EXPECT_EQ(fits[0].size(), k_small_limit);
        Parts const over =
            encodeRecordDeltaParts(SnapshotRecords{}, twoAgents(exact + 1), c, k_small_limit);
        ASSERT_EQ(over.size(), 2U);
        std::vector<SnapshotRecords> const decoded = decodeAll(SnapshotRecords{}, over, c);
        EXPECT_EQ(section(decoded[0], RecordSection::k_agents).size(), 1U);
        EXPECT_EQ(section(decoded[1], RecordSection::k_agents).size(), 1U);
    }
}

/// The k_fields entry of `agent` without a base record, `head` being the target's.
Bytes fieldEntry(SnapshotRecord const& agent, Bytes const& head) {
    Bytes out;
    appendRecordEntry(out, RecordSection::k_agents, nullptr, agent, AgentEntryCoding::k_fields,
                      readRecordHeads({}, head));
    return out;
}

/// Whether `entry` stores `agent` whole: the record's bytes then end the entry (agent_entry.hpp).
bool storedWhole(Bytes const& entry, SnapshotRecord const& agent) {
    return entry.size() >= agent.bytes.size() &&
           std::equal(agent.bytes.rbegin(), agent.bytes.rend(), entry.rbegin());
}

/// `r` with random agent records: in every other one each byte is random, in the rest each byte
/// that can be random with the record still coded by fields.
SnapshotRecords withRandomAgents(SnapshotRecords r) {
    std::mt19937_64 rng(1);
    bool keep_fields = false;
    for (SnapshotRecord& agent : section(r, RecordSection::k_agents)) {
        for (std::byte& b : agent.bytes) {
            std::byte const before = b;
            b = static_cast<std::byte>(rng());
            if (keep_fields && storedWhole(fieldEntry(agent, r.head), agent)) b = before;
        }
        keep_fields = !keep_fields;
    }
    return r;
}

TEST(RecordDeltaPartsTest, AgentsWhoseEntriesAreLongerThanTheirRecordsKeepThePartsContract) {
    Stepped const st = stepped(64, k_lean);
    SnapshotRecords const target = withRandomAgents(st.at20);
    std::size_t longer_by_fields = 0;
    std::size_t longer_whole = 0;
    for (SnapshotRecord const& agent : section(target, RecordSection::k_agents)) {
        Bytes const entry = fieldEntry(agent, target.head);
        if (entry.size() <= agent.bytes.size()) continue;
        ++(storedWhole(entry, agent) ? longer_whole : longer_by_fields);
    }
    EXPECT_GT(longer_whole, 0U) << "test setup";
    EXPECT_GT(longer_by_fields, 0U) << "test setup";
    for (SnapshotRecords const& base : {st.at15, SnapshotRecords{}}) {
        for (std::size_t limit : {k_wire_limit, k_small_limit, std::size_t{100}})
            expectPartsContract(base, target, AgentEntryCoding::k_fields, limit);
    }
}

TEST(RecordDeltaPartsTest, OnlyPartZeroCarriesTheTail) {
    Stepped const st = stepped(16, k_lean);
    SnapshotRecords target = st.at20;
    target.tail = Bytes(12, std::byte{0x3C});
    Parts const parts = encodeRecordDeltaParts(st.at15, target, AgentEntryCoding::k_fields, 120);
    ASSERT_GE(parts.size(), 2U);
    std::vector<SnapshotRecords> const decoded =
        decodeAll(st.at15, parts, AgentEntryCoding::k_fields);
    EXPECT_EQ(decoded[0].tail, target.tail);
    for (std::size_t i = 1; i < decoded.size(); ++i) EXPECT_TRUE(decoded[i].tail.empty());
    EXPECT_EQ(joinRecordParts(decoded), target);
}

TEST(RecordDeltaPartsTest, JoiningASubsetGivesExactlyThosePartsEntries) {
    Stepped const st = stepped(16, S::k_full);
    SnapshotRecords const target = withEverySection(st.at20);
    Parts const parts =
        encodeRecordDeltaParts(SnapshotRecords{}, target, AgentEntryCoding::k_fields, 300);
    ASSERT_GE(parts.size(), 3U);
    std::vector<SnapshotRecords> const decoded =
        decodeAll(SnapshotRecords{}, parts, AgentEntryCoding::k_fields);
    std::vector<SnapshotRecords> subset;
    for (std::size_t i = 0; i < decoded.size(); ++i) {
        if (i != 1) subset.push_back(decoded[i]);
    }
    SnapshotRecords const joined = joinRecordParts(subset);
    EXPECT_EQ(joined.head, target.head);
    EXPECT_EQ(joined.tail, target.tail);
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        std::vector<SnapshotRecord> want;
        for (SnapshotRecords const& p : subset) {
            want.insert(want.end(), p.sections[s].begin(), p.sections[s].end());
        }
        EXPECT_EQ(joined.sections[s], want) << s;
    }
    EXPECT_EQ(allEntries(joined), allEntries(target) - allEntries(decoded[1]));
}

TEST(JoinRecordPartsTest, NoPartsGiveEmptyRecords) {
    EXPECT_EQ(joinRecordParts({}), SnapshotRecords{});
}

TEST(JoinRecordPartsTest, HeadAndTailComeFromTheFirstAndSectionsConcatenateInOrder) {
    SnapshotRecords a;
    a.head = Bytes{std::byte{1}};
    a.tail = Bytes{std::byte{2}};
    section(a, RecordSection::k_agents) = {{1, Bytes{std::byte{0x10}}}};
    section(a, RecordSection::k_flags) = {{0, Bytes{std::byte{0x20}}}};
    SnapshotRecords b;
    b.head = Bytes{std::byte{9}};
    b.tail = Bytes{std::byte{8}};
    section(b, RecordSection::k_agents) = {{2, Bytes{std::byte{0x11}}}};
    section(b, RecordSection::k_explosions) = {{5, Bytes{std::byte{0x30}}}};
    std::vector<SnapshotRecords> const parts{a, b};
    SnapshotRecords const j = joinRecordParts(parts);
    EXPECT_EQ(j.head, a.head);
    EXPECT_EQ(j.tail, a.tail);
    std::vector<SnapshotRecord> const agents{{1, Bytes{std::byte{0x10}}},
                                             {2, Bytes{std::byte{0x11}}}};
    EXPECT_EQ(section(j, RecordSection::k_agents), agents);
    EXPECT_EQ(section(j, RecordSection::k_flags), section(a, RecordSection::k_flags));
    EXPECT_EQ(section(j, RecordSection::k_explosions), section(b, RecordSection::k_explosions));
    std::vector<SnapshotRecords> const reversed{b, a};
    EXPECT_EQ(joinRecordParts(reversed).head, b.head);
}

}  // namespace
}  // namespace unbound
