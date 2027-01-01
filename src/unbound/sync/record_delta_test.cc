/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/record_delta.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/agent_entry.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

Bytes bytesOf(std::initializer_list<int> values) {
    Bytes out;
    for (int v : values) out.push_back(static_cast<std::byte>(v));
    return out;
}

Bytes filled(std::size_t n, int value) { return Bytes(n, static_cast<std::byte>(value)); }

Bytes cat(std::initializer_list<Bytes> parts) {
    Bytes out;
    for (Bytes const& p : parts) out.insert(out.end(), p.begin(), p.end());
    return out;
}

Bytes varint(std::uint64_t v) {
    Bytes out;
    do {
        std::uint8_t b = v & 0x7F;
        v >>= 7;
        if (v != 0) b |= 0x80;
        out.push_back(static_cast<std::byte>(b));
    } while (v != 0);
    return out;
}

std::vector<SnapshotRecord>& section(SnapshotRecords& r, RecordSection s) {
    return r.sections[static_cast<std::size_t>(s)];
}

SnapshotRecords withHead(Bytes head) {
    SnapshotRecords r;
    r.head = std::move(head);
    return r;
}

/// The delta of two records that differ only in head: body(head), six empty sections, tail marker
/// 0.
Bytes headOnlyDelta(Bytes const& head_body) { return cat({head_body, filled(6, 0), bytesOf({0})}); }

void expectRoundTrip(SnapshotRecords const& base, SnapshotRecords const& target) {
    Bytes const delta = encodeRecordDelta(base, target);
    EXPECT_EQ(decodeRecordDelta(base, delta), target);
    EXPECT_EQ(encodeRecordDelta(base, target), delta);  // deterministic
}

std::size_t identicalSizeFormula(SnapshotRecords const& r) {
    std::size_t n = 2;
    for (auto const& s : r.sections) {
        n += varint(s.size()).size();
        for (SnapshotRecord const& rec : s) n += varint(rec.key).size() + 1;
    }
    return n;
}

// ---- Hand-made records ----

SnapshotRecord rec(std::uint64_t key, Bytes bytes) { return {key, std::move(bytes)}; }

SnapshotRecords handMade() {
    SnapshotRecords r;
    r.head = bytesOf({0xA1, 0x00, 0x05, 0x07});
    section(r, RecordSection::k_agents) = {rec(7, filled(40, 0x11)), rec(3, filled(60, 0x22)),
                                           rec(42, bytesOf({1, 2, 3, 4, 5}))};
    section(r, RecordSection::k_projectiles) = {rec(1ULL << 40, filled(30, 0x33))};
    section(r, RecordSection::k_explosions) = {rec(0, filled(20, 0x44)), rec(1, filled(20, 0x45))};
    section(r, RecordSection::k_deployables) = {rec(1001, filled(50, 0x55))};
    section(r, RecordSection::k_flags) = {rec(0, filled(10, 0x66))};
    section(r, RecordSection::k_rubber_patches) = {rec(0, filled(8, 0x77))};
    return r;
}

TEST(RecordDeltaTest, IdenticalRecordsRoundTrip) {
    expectRoundTrip(handMade(), handMade());
    expectRoundTrip(SnapshotRecords{}, SnapshotRecords{});
}

TEST(RecordDeltaTest, DefaultBaseAgainstNonEmptyTargetRoundTrips) {
    expectRoundTrip(SnapshotRecords{}, handMade());
}

TEST(RecordDeltaTest, NonEmptyBaseAgainstDefaultTargetRoundTrips) {
    expectRoundTrip(handMade(), SnapshotRecords{});
}

TEST(RecordDeltaTest, AnAgentAddedAtFrontMiddleOrEndRoundTrips) {
    SnapshotRecords const base = handMade();
    for (std::size_t at : {std::size_t{0}, std::size_t{1}, std::size_t{3}}) {
        SnapshotRecords target = base;
        auto& agents = section(target, RecordSection::k_agents);
        agents.insert(agents.begin() + static_cast<std::ptrdiff_t>(at), rec(99, filled(44, 0x5A)));
        expectRoundTrip(base, target);
    }
}

TEST(RecordDeltaTest, AnAgentRemovedRoundTrips) {
    SnapshotRecords const base = handMade();
    SnapshotRecords target = base;
    auto& agents = section(target, RecordSection::k_agents);
    agents.erase(agents.begin() + 1);
    expectRoundTrip(base, target);
}

TEST(RecordDeltaTest, ReorderedAgentsRoundTrip) {
    SnapshotRecords const base = handMade();
    SnapshotRecords target = base;
    auto& agents = section(target, RecordSection::k_agents);
    std::swap(agents[0], agents[2]);
    agents[1].bytes[5] = std::byte{0x99};
    expectRoundTrip(base, target);
}

TEST(RecordDeltaTest, ARecordGrowingOrShrinkingUnderTheSameKeyRoundTrips) {
    SnapshotRecords const base = handMade();
    SnapshotRecords longer = base;
    auto& grow = section(longer, RecordSection::k_agents)[0].bytes;
    grow.insert(grow.end(), {std::byte{0}, std::byte{0}, std::byte{9}, std::byte{0}});
    expectRoundTrip(base, longer);
    expectRoundTrip(longer, base);
}

TEST(RecordDeltaTest, AChangedHeadWithUnchangedSectionsRoundTrips) {
    SnapshotRecords const base = handMade();
    SnapshotRecords target = base;
    target.head[1] = std::byte{0x10};
    expectRoundTrip(base, target);
}

TEST(RecordDeltaTest, TailInTargetOnlyBaseOnlyOrBothRoundTrips) {
    SnapshotRecords const plain = handMade();
    SnapshotRecords with_tail = plain;
    with_tail.tail = bytesOf({1, 2, 3, 0, 0, 7});
    SnapshotRecords other_tail = plain;
    other_tail.tail = bytesOf({1, 9, 3});
    expectRoundTrip(plain, with_tail);
    expectRoundTrip(with_tail, plain);
    expectRoundTrip(with_tail, other_tail);
}

TEST(RecordDeltaTest, TheFirstOfTwoBaseRecordsUnderOneKeyIsTheBase) {
    SnapshotRecords base;
    section(base, RecordSection::k_agents) = {rec(5, filled(4, 0x01)), rec(5, filled(4, 0x02))};
    SnapshotRecords target;
    section(target, RecordSection::k_agents) = {rec(5, filled(4, 0x01))};
    expectRoundTrip(base, target);
    // Equal to the first base record: key varint plus one marker byte.
    EXPECT_EQ(encodeRecordDelta(base, target),
              cat({bytesOf({0}), bytesOf({1, 5, 0}), filled(5, 0), bytesOf({0})}));
    SnapshotRecords second = target;
    section(second, RecordSection::k_agents)[0].bytes = filled(4, 0x02);
    expectRoundTrip(base, second);
}

// ---- Size of the canonical form ----

TEST(RecordDeltaTest, IdenticalRecordsCostTheHeaderFormula) {
    SnapshotRecords const r = handMade();
    EXPECT_EQ(encodeRecordDelta(r, r).size(), identicalSizeFormula(r));
    EXPECT_EQ(encodeRecordDelta(SnapshotRecords{}, SnapshotRecords{}).size(), 8u);
    SnapshotRecords big_keys;
    for (std::uint64_t k :
         {std::uint64_t{127}, std::uint64_t{128}, std::numeric_limits<std::uint64_t>::max()}) {
        section(big_keys, RecordSection::k_deployables).push_back(rec(k, bytesOf({1})));
    }
    EXPECT_EQ(encodeRecordDelta(big_keys, big_keys).size(), identicalSizeFormula(big_keys));
}

TEST(RecordDeltaTest, ARecordEqualToItsBaseCostsItsKeyPlusOneByte) {
    SnapshotRecords base;
    section(base, RecordSection::k_flags) = {rec(300, filled(12, 0x3C))};
    EXPECT_EQ(encodeRecordDelta(base, base), cat({bytesOf({0}), filled(4, 0), bytesOf({1}),
                                                  varint(300), bytesOf({0}), bytesOf({0, 0})}));
}

// ---- Format boundaries (canonical bytes pinned from the header's format) ----

TEST(RecordDeltaTest, LiteralRunsOf14_15And16UseTheNibbleAndItsExtension) {
    // Missing base head -> pad(base) is zeros, so literal bytes equal the target bytes.
    SnapshotRecords const base;
    EXPECT_EQ(encodeRecordDelta(base, withHead(filled(14, 0xAB))),
              headOnlyDelta(cat({varint(15), bytesOf({0x0E}), filled(14, 0xAB)})));
    EXPECT_EQ(encodeRecordDelta(base, withHead(filled(15, 0xAB))),
              headOnlyDelta(cat({varint(16), bytesOf({0x0F, 0x00}), filled(15, 0xAB)})));
    EXPECT_EQ(encodeRecordDelta(base, withHead(filled(16, 0xAB))),
              headOnlyDelta(cat({varint(17), bytesOf({0x0F, 0x01}), filled(16, 0xAB)})));
    for (std::size_t n : {14u, 15u, 16u}) expectRoundTrip(base, withHead(filled(n, 0xAB)));
}

TEST(RecordDeltaTest, ZeroRunsOf14_15And16UseTheNibbleAndItsExtension) {
    for (std::size_t z : {14u, 15u, 16u}) {
        SnapshotRecords const base = withHead(filled(z, 0x11));
        SnapshotRecords const target = withHead(cat({filled(z, 0x11), bytesOf({0x22})}));
        Bytes token = z < 15 ? bytesOf({static_cast<int>(z << 4) | 1})
                             : cat({bytesOf({0xF1}), varint(z - 15)});
        EXPECT_EQ(encodeRecordDelta(base, target),
                  headOnlyDelta(cat({varint(z + 2), token, bytesOf({0x22})})))
            << z;
        expectRoundTrip(base, target);
    }
}

TEST(RecordDeltaTest, BothNibblesAt15CarryZeroThenLiteralExtension) {
    SnapshotRecords const base = withHead(filled(16, 0x11));
    SnapshotRecords const target = withHead(cat({filled(16, 0x11), filled(17, 0x22)}));
    EXPECT_EQ(encodeRecordDelta(base, target),
              headOnlyDelta(cat({varint(34), bytesOf({0xFF, 0x01, 0x02}), filled(17, 0x22)})));
    expectRoundTrip(base, target);
}

TEST(RecordDeltaTest, LiteralsAreXorWithTheBaseAndRunsAlternateMaximally) {
    SnapshotRecords const base = withHead(bytesOf({0x0F, 0x01, 0x02, 0x03, 0x04}));
    SnapshotRecords const target = withHead(bytesOf({0xF0, 0x01, 0x02, 0x03, 0x04}));
    // literal 0x0F^0xF0 = 0xFF, then a trailing zero run with l = 0.
    EXPECT_EQ(encodeRecordDelta(base, target), headOnlyDelta(bytesOf({0x06, 0x01, 0xFF, 0x40})));
    SnapshotRecords const middle = withHead(bytesOf({0x0F, 0x01, 0x07, 0x07, 0x04}));
    EXPECT_EQ(encodeRecordDelta(base, middle),
              headOnlyDelta(bytesOf({0x06, 0x22, 0x05, 0x04, 0x10})));
    expectRoundTrip(base, target);
    expectRoundTrip(base, middle);
}

TEST(RecordDeltaTest, KeysTakeOneTwoOrTenVarintBytes) {
    struct Case {
        std::uint64_t key;
        Bytes encoded;
    };
    for (Case const& c : {Case{127, bytesOf({0x7F})}, Case{128, bytesOf({0x80, 0x01})},
                          Case{std::numeric_limits<std::uint64_t>::max(),
                               cat({filled(9, 0xFF), bytesOf({0x01})})}}) {
        SnapshotRecords target;
        section(target, RecordSection::k_agents) = {rec(c.key, bytesOf({0x05}))};
        EXPECT_EQ(encodeRecordDelta(SnapshotRecords{}, target),
                  cat({bytesOf({0, 1}), c.encoded, bytesOf({0x02, 0x01, 0x05}), filled(6, 0)}))
            << c.key;
        expectRoundTrip(SnapshotRecords{}, target);
        expectRoundTrip(target, target);
    }
}

TEST(RecordDeltaTest, AnEmptyRecordAgainstANonEmptyBaseIsMarkerOne) {
    SnapshotRecords const base = withHead(filled(9, 0x31));
    EXPECT_EQ(encodeRecordDelta(base, SnapshotRecords{}), headOnlyDelta(bytesOf({0x01})));
    expectRoundTrip(base, SnapshotRecords{});

    SnapshotRecords keyed_base;
    section(keyed_base, RecordSection::k_flags) = {rec(4, filled(3, 0x31))};
    SnapshotRecords keyed_target;
    section(keyed_target, RecordSection::k_flags) = {rec(4, {})};
    EXPECT_EQ(encodeRecordDelta(keyed_base, keyed_target),
              cat({bytesOf({0}), filled(4, 0), bytesOf({1, 4, 1}), bytesOf({0, 0})}));
    expectRoundTrip(keyed_base, keyed_target);
}

TEST(RecordDeltaTest, AnEmptyKeyedRecordWithoutABaseIsNotMarkerZero) {
    SnapshotRecords target;
    section(target, RecordSection::k_agents) = {rec(4, {})};
    EXPECT_EQ(encodeRecordDelta(SnapshotRecords{}, target),
              cat({bytesOf({0, 1, 4, 1}), filled(6, 0)}));
    expectRoundTrip(SnapshotRecords{}, target);
}

TEST(RecordDeltaTest, ARecordOfExactlyTheMaximumLengthRoundTrips) {
    Bytes big(k_max_record_bytes);
    for (std::size_t i = 0; i < big.size(); ++i) big[i] = static_cast<std::byte>((i * 7) % 251);
    SnapshotRecords target;
    target.head = big;
    target.tail = big;
    section(target, RecordSection::k_projectiles) = {rec(1, big)};
    expectRoundTrip(SnapshotRecords{}, target);
    SnapshotRecords base = target;
    base.head[100] = std::byte{0xEE};
    expectRoundTrip(base, target);
}

// ---- Malformed input ----

TEST(RecordDeltaTest, ADeltaCutShortAtAnyOffsetThrows) {
    SnapshotRecords const base = handMade();
    SnapshotRecords target = base;
    target.head[0] = std::byte{0x00};
    section(target, RecordSection::k_agents)[1].bytes[30] = std::byte{0x01};
    section(target, RecordSection::k_agents).push_back(rec(200, filled(20, 0x02)));
    target.tail = bytesOf({4, 5});
    Bytes const delta = encodeRecordDelta(base, target);
    for (std::size_t n = 0; n < delta.size(); ++n) {
        Bytes const cut(delta.begin(), delta.begin() + static_cast<std::ptrdiff_t>(n));
        EXPECT_THROW((void)decodeRecordDelta(base, cut), std::runtime_error) << n;
    }
}

TEST(RecordDeltaTest, AnElevenByteVarintThrows) {
    Bytes const delta = cat({filled(10, 0x80), bytesOf({0x00}), filled(7, 0)});
    EXPECT_THROW((void)decodeRecordDelta(SnapshotRecords{}, delta), std::runtime_error);
}

TEST(RecordDeltaTest, AVarintAboveUint64MaxThrows) {
    Bytes const delta = cat({filled(9, 0x80), bytesOf({0x02}), filled(7, 0)});
    EXPECT_THROW((void)decodeRecordDelta(SnapshotRecords{}, delta), std::runtime_error);
    // The ten-byte UINT64_MAX itself is a valid key.
    SnapshotRecords base;
    section(base, RecordSection::k_agents) = {
        rec(std::numeric_limits<std::uint64_t>::max(), bytesOf({1}))};
    Bytes const max_key =
        cat({bytesOf({0, 1}), filled(9, 0xFF), bytesOf({0x01, 0x00}), filled(6, 0)});
    EXPECT_EQ(decodeRecordDelta(base, max_key), base);
}

TEST(RecordDeltaTest, MarkerZeroForAKeyAbsentFromTheBaseSectionThrows) {
    Bytes const delta = cat({bytesOf({0, 1, 5, 0}), filled(6, 0)});
    EXPECT_THROW((void)decodeRecordDelta(SnapshotRecords{}, delta), std::runtime_error);
    // The key exists, but in another section of the base.
    SnapshotRecords other;
    section(other, RecordSection::k_flags) = {rec(5, bytesOf({1}))};
    EXPECT_THROW((void)decodeRecordDelta(other, delta), std::runtime_error);
    // Marker 0 for head and tail is always legal, even against an empty base.
    EXPECT_EQ(decodeRecordDelta(SnapshotRecords{}, filled(8, 0)), SnapshotRecords{});
}

TEST(RecordDeltaTest, ARecordLengthAboveTheMaximumThrows) {
    Bytes const delta = cat({varint(k_max_record_bytes + 2), bytesOf({0xF0}),
                             varint(k_max_record_bytes), bytesOf({0x10}), filled(7, 0)});
    EXPECT_THROW((void)decodeRecordDelta(SnapshotRecords{}, delta), std::runtime_error);
}

TEST(RecordDeltaTest, ATokenWithNoRunsThrows) {
    EXPECT_THROW((void)decodeRecordDelta(SnapshotRecords{},
                                         cat({bytesOf({0x02, 0x00, 0x01, 0x05}), filled(7, 0)})),
                 std::runtime_error);
}

TEST(RecordDeltaTest, ATokenRunningPastTheRecordLengthThrows) {
    // L = 1, literal run 2.
    EXPECT_THROW((void)decodeRecordDelta(SnapshotRecords{},
                                         cat({bytesOf({0x02, 0x02, 0x05, 0x06}), filled(7, 0)})),
                 std::runtime_error);
    // L = 1, zero run 2.
    EXPECT_THROW(
        (void)decodeRecordDelta(SnapshotRecords{}, cat({bytesOf({0x02, 0x20}), filled(7, 0)})),
        std::runtime_error);
}

TEST(RecordDeltaTest, ASectionCountAboveHalfTheRemainingBytesThrows) {
    // After the agent count 5 there are 9 bytes left: 9 / 2 = 4 < 5.
    EXPECT_THROW(
        (void)decodeRecordDelta(SnapshotRecords{}, cat({bytesOf({0x00, 0x05}), filled(9, 0)})),
        std::runtime_error);
}

/// A delta that rebuilds a head of `head_len` zero-run bytes and `records` agent records of
/// `record_len` zero-run bytes each, against an empty base.
Bytes zeroRunDelta(std::size_t head_len, std::size_t records, std::size_t record_len) {
    auto body = [](std::size_t len) {
        if (len == 0) return bytesOf({1});
        if (len < 15) return cat({varint(len + 1), bytesOf({static_cast<int>(len << 4)})});
        return cat({varint(len + 1), bytesOf({0xF0}), varint(len - 15)});
    };
    Bytes delta = cat({body(head_len), varint(records)});
    for (std::size_t i = 0; i < records; ++i) delta = cat({delta, varint(i), body(record_len)});
    return cat({delta, filled(6, 0)});
}

// The budget counts head, tail and record bytes plus k_record_object_charge per section record.
TEST(RecordDeltaTest, ARebuiltTotalAtTheMaximumDecodesAndOneByteMoreThrows) {
    std::size_t const records = 16;
    std::size_t const record_len = k_max_rebuilt_snapshot_bytes / records - k_record_object_charge;
    ASSERT_LE(record_len, k_max_record_bytes);
    ASSERT_EQ(records * (record_len + k_record_object_charge), k_max_rebuilt_snapshot_bytes);

    SnapshotRecords const at_limit =
        decodeRecordDelta(SnapshotRecords{}, zeroRunDelta(0, records, record_len));
    ASSERT_EQ(at_limit.sections[0].size(), records);
    EXPECT_EQ(at_limit.sections[0][0].bytes, Bytes(record_len, std::byte{0}));
    EXPECT_THROW((void)decodeRecordDelta(SnapshotRecords{}, zeroRunDelta(1, records, record_len)),
                 std::runtime_error);
    EXPECT_THROW(
        (void)decodeRecordDelta(SnapshotRecords{}, zeroRunDelta(0, records, record_len + 1)),
        std::runtime_error);
}

TEST(RecordDeltaTest, EmptyRecordsAreChargedTheirObjectSize) {
    // Empty records cost only k_record_object_charge each; one past the budget throws.
    std::size_t const fit = k_max_rebuilt_snapshot_bytes / k_record_object_charge;
    std::size_t const head = k_max_rebuilt_snapshot_bytes - fit * k_record_object_charge;
    EXPECT_EQ(decodeRecordDelta(SnapshotRecords{}, zeroRunDelta(head, fit, 0)).sections[0].size(),
              fit);
    EXPECT_THROW((void)decodeRecordDelta(SnapshotRecords{}, zeroRunDelta(head + 1, fit, 0)),
                 std::runtime_error);
    EXPECT_THROW((void)decodeRecordDelta(SnapshotRecords{}, zeroRunDelta(0, fit + 1, 0)),
                 std::runtime_error);
}

// ---- Decoding against another base ----

TEST(RecordDeltaTest, ABaseDifferingOnlyInARecordTheTargetLacksStillDecodesTheTarget) {
    SnapshotRecords const base = handMade();
    SnapshotRecords target = base;
    section(target, RecordSection::k_agents)[0].bytes[3] = std::byte{0x01};
    section(target, RecordSection::k_agents)
        .erase(section(target, RecordSection::k_agents).begin() + 1);
    Bytes const delta = encodeRecordDelta(base, target);

    SnapshotRecords other = base;
    section(other, RecordSection::k_agents)[1].bytes.assign(7, std::byte{0x7E});  // key 3, unused
    section(other, RecordSection::k_agents).push_back(rec(555, filled(9, 1)));
    EXPECT_EQ(decodeRecordDelta(other, delta), target);
}

TEST(RecordDeltaTest, ABaseDifferingOnlyPastTheRebuiltLengthStillDecodesTheTarget) {
    SnapshotRecords const base = handMade();
    SnapshotRecords target = base;
    auto& t0 = section(target, RecordSection::k_agents)[0].bytes;
    t0.resize(20);
    t0[2] = std::byte{0x00};
    target.head.resize(2);
    Bytes const delta = encodeRecordDelta(base, target);

    SnapshotRecords other = base;
    auto& o0 = section(other, RecordSection::k_agents)[0].bytes;
    for (std::size_t i = 20; i < o0.size(); ++i) o0[i] = std::byte{0xC3};
    o0.push_back(std::byte{0x42});
    other.head.push_back(std::byte{0x99});
    other.head[3] = std::byte{0x98};
    EXPECT_EQ(decodeRecordDelta(other, delta), target);
}

TEST(RecordDeltaTest, AShorterBaseRecordWhosePaddingMatchesTheZeroTailReproducesTheTarget) {
    SnapshotRecords base;
    section(base, RecordSection::k_agents) = {rec(5, bytesOf({0x0A, 0x0B, 0, 0}))};
    SnapshotRecords target;
    section(target, RecordSection::k_agents) = {rec(5, bytesOf({0x0C, 0x0B, 0, 0}))};
    Bytes const delta = encodeRecordDelta(base, target);

    SnapshotRecords shorter;
    section(shorter, RecordSection::k_agents) = {rec(5, bytesOf({0x0A, 0x0B}))};
    EXPECT_EQ(decodeRecordDelta(shorter, delta), target);
    SnapshotRecords shorter_differing;
    section(shorter_differing, RecordSection::k_agents) = {rec(5, bytesOf({0x0A, 0x0C}))};
    try {
        EXPECT_NE(decodeRecordDelta(shorter_differing, delta), target);
    } catch (std::runtime_error const&) {
        SUCCEED();
    }
}

TEST(RecordDeltaTest, MarkerZeroOnAnEntryWhoseFirstBaseRecordDiffersDoesNotReproduceTheTarget) {
    SnapshotRecords base;
    section(base, RecordSection::k_agents) = {rec(5, filled(4, 0x01))};
    SnapshotRecords const target = base;
    Bytes const delta = encodeRecordDelta(base, target);

    SnapshotRecords other;
    section(other, RecordSection::k_agents) = {rec(5, filled(4, 0x02)), rec(5, filled(4, 0x01))};
    try {
        EXPECT_NE(decodeRecordDelta(other, delta), target);
    } catch (std::runtime_error const&) {
        SUCCEED();
    }
    // Marker 0 needs the full record: a zero-padded longer base record is not the same.
    SnapshotRecords longer;
    section(longer, RecordSection::k_agents) = {rec(5, cat({filled(4, 0x01), bytesOf({0})}))};
    try {
        EXPECT_NE(decodeRecordDelta(longer, delta), target);
    } catch (std::runtime_error const&) {
        SUCCEED();
    }
}

TEST(RecordDeltaTest, MarkerZeroOnTheHeadNeedsTheWholeBaseHead) {
    SnapshotRecords const base = withHead(bytesOf({1, 2}));
    Bytes const delta = encodeRecordDelta(base, base);
    EXPECT_EQ(decodeRecordDelta(withHead(bytesOf({1, 2})), delta), base);
    try {
        EXPECT_NE(decodeRecordDelta(withHead(bytesOf({1, 2, 0})), delta), base);
    } catch (std::runtime_error const&) {
        SUCCEED();
    }
}

TEST(RecordDeltaTest, ABaseDifferingInAUsedRecordDoesNotReproduceTheTarget) {
    SnapshotRecords const base = handMade();
    SnapshotRecords target = base;
    section(target, RecordSection::k_agents)[0].bytes[3] = std::byte{0x01};
    Bytes const delta = encodeRecordDelta(base, target);

    SnapshotRecords other = base;
    section(other, RecordSection::k_agents)[0].bytes[10] = std::byte{0x5F};
    try {
        EXPECT_NE(decodeRecordDelta(other, delta), target);
    } catch (std::runtime_error const&) {
        SUCCEED();
    }
}

TEST(RecordDeltaTest, ABytePastTheTailThrows) {
    SnapshotRecords const base = handMade();
    SnapshotRecords target = base;
    target.head[0] = std::byte{0x00};
    Bytes delta = encodeRecordDelta(base, target);
    ASSERT_EQ(decodeRecordDelta(base, delta), target);
    delta.push_back(std::byte{0});
    EXPECT_THROW((void)decodeRecordDelta(base, delta), std::runtime_error);
}

// ---- Real worlds ----

constexpr SnapshotSections k_without_rounds =
    SnapshotSections::k_agents_only | SnapshotSections::k_deployables;
constexpr std::size_t k_smoke_agents = 32;

WorldState makeCrowd() {
    WorldState w;
    for (std::size_t i = 0; i < k_smoke_agents; ++i) {
        w.agents.push_back(makeAgent(static_cast<double>(i) * 1500.0,
                                     3000.0 + static_cast<double>(i % 4) * 500.0, i + 1));
    }
    return w;
}

WorldInput crowdInput(int t) {
    WorldInput wi;
    for (std::size_t i = 0; i < k_smoke_agents; ++i) {
        wi.agent_inputs.push_back(i % 2 == 0 ? egoInput(t) : botInput(t));
    }
    return wi;
}

std::vector<SnapshotRecords> stepCrowd(int ticks, SnapshotSections mask) {
    GameMap const map = makeFlatMap();
    WorldState w = makeCrowd();
    std::vector<SnapshotRecords> out{snapshotRecords(w, mask)};
    for (int t = 1; t <= ticks; ++t) {
        w = stepWorld(w, crowdInput(t), map);
        out.push_back(snapshotRecords(w, mask));
    }
    return out;
}

TEST(RecordDeltaTest, RealWorldRecordsRoundTripInEveryDirection) {
    std::vector<SnapshotRecords> const steps = stepCrowd(3, SnapshotSections::k_full);
    expectRoundTrip(steps[0], steps[3]);
    expectRoundTrip(steps[3], steps[0]);
    expectRoundTrip(SnapshotRecords{}, steps[2]);
    expectRoundTrip(steps[2], SnapshotRecords{});
    expectRoundTrip(steps[1], steps[1]);
    EXPECT_EQ(encodeRecordDelta(steps[2], steps[2]).size(), identicalSizeFormula(steps[2]));

    SnapshotRecords fewer = steps[3];
    auto& agents = section(fewer, RecordSection::k_agents);
    agents.erase(agents.begin() + 10);
    std::swap(agents[0], agents[5]);
    expectRoundTrip(steps[0], fewer);
}

TEST(RecordDeltaTest, ARopeGainingAndLosingPivotsRoundTrips) {
    WorldState w = makeCrowd();
    SnapshotRecords const none = snapshotRecords(w);
    w.agents[3].live.grapple.pivot_count = 2;
    SnapshotRecords const two = snapshotRecords(w);
    ASSERT_NE(none.sections[0][3].bytes.size(), two.sections[0][3].bytes.size());
    expectRoundTrip(none, two);
    expectRoundTrip(two, none);
}

TEST(RecordDeltaTest, PresentationTailRoundTrips) {
    WorldState const w = makeCrowd();
    WorldPresentation p;
    p.agents[1].ski_preparing = true;
    SnapshotRecords const with_tail =
        snapshotRecords(w, SnapshotSections::k_full | SnapshotSections::k_presentation, &p);
    SnapshotRecords const without = snapshotRecords(w, SnapshotSections::k_full);
    expectRoundTrip(without, with_tail);
    expectRoundTrip(with_tail, without);
}

// Smoke: 32 moving agents, 5 ticks: exact, at most a quarter of the snapshot without rounds, and
// decoding against another tick's records stays memory-safe.
TEST(RecordDeltaTest, ThirtyTwoMovingAgentsFitAQuarterOfTheSnapshotWithoutRounds) {
    GameMap const map = makeFlatMap();
    WorldState w = makeCrowd();
    SnapshotRecords const before = snapshotRecords(w, k_without_rounds);
    SnapshotRecords other_tick;
    for (int t = 1; t <= 5; ++t) {
        w = stepWorld(w, crowdInput(t), map);
        if (t == 2) other_tick = snapshotRecords(w, k_without_rounds);
    }
    SnapshotRecords const after = snapshotRecords(w, k_without_rounds);
    ASSERT_EQ(after.sections[0].size(), k_smoke_agents);
    std::size_t moved = 0;
    for (std::size_t i = 0; i < k_smoke_agents; ++i) {
        if (after.sections[0][i].bytes != before.sections[0][i].bytes) ++moved;
    }
    EXPECT_EQ(moved, k_smoke_agents);

    Bytes const delta = encodeRecordDelta(before, after);
    EXPECT_EQ(decodeRecordDelta(before, delta), after);
    EXPECT_LE(delta.size() * 4, serializeWorldState(w, k_without_rounds).size());

    // other_tick's head (its tick) differs from before's, so the target cannot come back.
    ASSERT_NE(other_tick.head, before.head);
    try {
        SnapshotRecords const wrong = decodeRecordDelta(other_tick, delta);
        EXPECT_NE(wrong, after);
    } catch (std::runtime_error const&) {
        SUCCEED();
    }
}

// ---- Agent entry coding ----

using S = SnapshotSections;
constexpr S k_net = S::k_full | S::k_per_viewer | S::k_expiry_ticks;
constexpr AgentEntryCoding k_codings[] = {AgentEntryCoding::k_bytes, AgentEntryCoding::k_fields};

/// Round trip under both codings, and k_bytes equal to the defaulted call.
void expectRoundTripBoth(SnapshotRecords const& base, SnapshotRecords const& target) {
    for (AgentEntryCoding c : k_codings) {
        EXPECT_EQ(decodeRecordDelta(base, encodeRecordDelta(base, target, c), c), target)
            << static_cast<int>(c);
    }
    EXPECT_EQ(encodeRecordDelta(base, target, AgentEntryCoding::k_bytes),
              encodeRecordDelta(base, target));
}

TEST(AgentEntryCodingTest, GenericRecordsRoundTripUnderBothCodings) {
    SnapshotRecords const hm = handMade();
    SnapshotRecords changed = hm;
    section(changed, RecordSection::k_agents)[1].bytes[7] = std::byte{0x01};
    section(changed, RecordSection::k_agents).push_back(rec(99, filled(44, 0x5A)));
    std::swap(section(changed, RecordSection::k_agents)[0],
              section(changed, RecordSection::k_agents)[2]);
    expectRoundTripBoth(hm, hm);
    expectRoundTripBoth(SnapshotRecords{}, hm);
    expectRoundTripBoth(hm, SnapshotRecords{});
    expectRoundTripBoth(hm, changed);
    expectRoundTripBoth(changed, hm);
    EXPECT_EQ(encodeRecordDelta(hm, hm, AgentEntryCoding::k_fields).size(),
              identicalSizeFormula(hm));
}

/// The 32-agent crowd stepped `ticks` ticks, records with the network sections for owner 1.
std::vector<SnapshotRecords> stepNet(int ticks) {
    GameMap const map = makeFlatMap();
    WorldState w = makeCrowd();
    std::vector<SnapshotRecords> out{snapshotRecords(w, k_net, nullptr, 1)};
    for (int t = 1; t <= ticks; ++t) {
        w = stepWorld(w, crowdInput(t), map);
        out.push_back(snapshotRecords(w, k_net, nullptr, 1));
    }
    return out;
}

TEST(AgentEntryCodingTest, SteppedNetworkRecordsRoundTripUnderBothCodings) {
    std::vector<SnapshotRecords> const steps = stepNet(10);
    SnapshotRecords const& b = steps[5];
    SnapshotRecords const& t = steps[10];
    expectRoundTripBoth(b, t);
    expectRoundTripBoth(t, b);

    SnapshotRecords added = t;
    auto& a_agents = section(added, RecordSection::k_agents);
    a_agents.push_back(rec(1000, a_agents[3].bytes));
    expectRoundTripBoth(b, added);
    SnapshotRecords removed = t;
    auto& r_agents = section(removed, RecordSection::k_agents);
    r_agents.erase(r_agents.begin() + 4);
    expectRoundTripBoth(b, removed);
    SnapshotRecords reordered = t;
    auto& o_agents = section(reordered, RecordSection::k_agents);
    std::swap(o_agents[0], o_agents[7]);
    std::swap(o_agents[2], o_agents[31]);
    expectRoundTripBoth(b, reordered);
    expectRoundTripBoth(reordered, b);
}

TEST(AgentEntryCodingTest, AnOwnerFormBaseAgainstAPublicFormTargetRoundTrips) {
    GameMap const map = makeFlatMap();
    WorldState w = makeCrowd();
    for (int t = 1; t <= 3; ++t) w = stepWorld(w, crowdInput(t), map);
    SnapshotRecords const owner1 = snapshotRecords(w, k_net, nullptr, 1);
    w = stepWorld(w, crowdInput(4), map);
    SnapshotRecords const owner2 = snapshotRecords(w, k_net, nullptr, 2);
    expectRoundTripBoth(owner1, owner2);
    expectRoundTripBoth(owner2, owner1);
}

TEST(AgentEntryCodingTest, IdenticalNetworkRecordsCostTheHeaderFormulaUnderBothCodings) {
    SnapshotRecords const r = stepNet(3).back();
    for (AgentEntryCoding c : k_codings) {
        EXPECT_EQ(encodeRecordDelta(r, r, c).size(), identicalSizeFormula(r))
            << static_cast<int>(c);
    }
}

TEST(AgentEntryCodingTest, TheFirstOfTwoBaseAgentsUnderOneKeyIsTheBaseUnderBothCodings) {
    std::vector<SnapshotRecords> const steps = stepNet(10);
    SnapshotRecords target = steps[10];
    auto& agents = section(target, RecordSection::k_agents);
    agents.resize(1);
    SnapshotRecord const first = agents[0];
    SnapshotRecord const second = rec(first.key, steps[5].sections[0].at(0).bytes);
    ASSERT_NE(first, second);
    SnapshotRecords base = target;
    section(base, RecordSection::k_agents) = {first, second};
    SnapshotRecords target_is_second = target;
    section(target_is_second, RecordSection::k_agents) = {second};
    for (AgentEntryCoding c : k_codings) {
        EXPECT_EQ(encodeRecordDelta(base, target, c).size(), identicalSizeFormula(target));
        EXPECT_GT(encodeRecordDelta(base, target_is_second, c).size(),
                  identicalSizeFormula(target_is_second));
    }
    expectRoundTripBoth(base, target);
    expectRoundTripBoth(base, target_is_second);
}

TEST(AgentEntryCodingTest, ABaseDifferingOnlyInAnAgentTheTargetLacksStillDecodesTheTarget) {
    std::vector<SnapshotRecords> const steps = stepNet(10);
    SnapshotRecords target = steps[10];
    auto& agents = section(target, RecordSection::k_agents);
    agents.erase(agents.begin() + 3);
    SnapshotRecords other = steps[5];
    section(other, RecordSection::k_agents)[3].bytes = filled(7, 0x7E);
    for (AgentEntryCoding c : k_codings) {
        EXPECT_EQ(decodeRecordDelta(other, encodeRecordDelta(steps[5], target, c), c), target)
            << static_cast<int>(c);
    }
}

// A capture changes only a zone flag's owner: the delta carries it, and a world decoded from the
// rebuilt records has it.
TEST(AgentEntryCodingTest, AChangedZoneFlagOwnerReachesTheReceiverThroughADelta) {
    WorldState w = makeCrowd();
    FlagState flag;
    flag.spawn.team_id = 0;
    flag.spawn.zone_index = 3;
    w.flags = {flag, flag};
    SnapshotRecords const base = snapshotRecords(w, k_net, nullptr, 1);
    w.flags[1].live.owner_team = 2;
    SnapshotRecords const target = snapshotRecords(w, k_net, nullptr, 1);
    ASSERT_NE(base, target);

    for (AgentEntryCoding c : k_codings) {
        SCOPED_TRACE(static_cast<int>(c));
        SnapshotRecords const rebuilt =
            decodeRecordDelta(base, encodeRecordDelta(base, target, c), c);
        WorldState const got = deserializeWorldState(joinSnapshotRecords(rebuilt));
        ASSERT_EQ(got.flags.size(), 2U);
        EXPECT_EQ(got.flags[0].live.owner_team, 0);
        EXPECT_EQ(got.flags[1].live.owner_team, 2);
        EXPECT_EQ(got.flags[0].spawn.zone_index, 3);
        EXPECT_EQ(got.flags[1].spawn.zone_index, 3);
    }
}

// ---- One entry, one body, the heads ----

SnapshotRecord const* firstWithKey(std::vector<SnapshotRecord> const& records, std::uint64_t key) {
    auto const it = std::ranges::find(records, key, &SnapshotRecord::key);
    return it == records.end() ? nullptr : &*it;
}

/// The delta put together from its one-entry functions: head body, per section the count and the
/// entries, tail body.
Bytes assembledDelta(SnapshotRecords const& base, SnapshotRecords const& target,
                     AgentEntryCoding coding) {
    std::optional<RecordHeads> const heads = readRecordHeads(base.head, target.head);
    Bytes out;
    appendRecordBody(out, base.head, target.head);
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        out = cat({out, varint(target.sections[s].size())});
        for (SnapshotRecord const& r : target.sections[s]) {
            appendRecordEntry(out, static_cast<RecordSection>(s),
                              firstWithKey(base.sections[s], r.key), r, coding, heads);
        }
    }
    appendRecordBody(out, base.tail, target.tail);
    return out;
}

/// Appends to every section of both sides one record per class: equal to its base, changed, absent
/// from the base, empty with and without a base; keys of one, two and ten varint bytes.
void addEntryClasses(SnapshotRecords& base, SnapshotRecords& target) {
    constexpr std::uint64_t k_max_key = std::numeric_limits<std::uint64_t>::max();
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        auto& b = base.sections[s];
        auto& t = target.sections[s];
        for (std::uint64_t key : {std::uint64_t{100}, std::uint64_t{300}, k_max_key}) {
            b.push_back(rec(key, filled(40, 0x31)));
            t.push_back(rec(key, filled(40, 0x31)));
        }
        for (std::uint64_t key : {std::uint64_t{101}, std::uint64_t{301}, k_max_key - 1}) {
            b.push_back(rec(key, filled(40, 0x31)));
            t.push_back(rec(key, cat({filled(20, 0x31), filled(150, 0x32)})));
        }
        for (std::uint64_t key : {std::uint64_t{102}, std::uint64_t{302}, k_max_key - 2}) {
            t.push_back(rec(key, filled(30, 0x33)));
        }
        b.push_back(rec(103, filled(12, 0x34)));
        t.push_back(rec(103, {}));
        t.push_back(rec(104, {}));
    }
}

TEST(RecordEntryTest, BodiesCountsAndEntriesPutTogetherAreTheRecordDelta) {
    std::vector<SnapshotRecords> const steps = stepNet(10);
    SnapshotRecords read_base = steps[5];
    SnapshotRecords read_target = steps[10];
    ASSERT_TRUE(readRecordHeads(read_base.head, read_target.head).has_value());
    SnapshotRecords blind_base = handMade();
    SnapshotRecords blind_target = handMade();
    blind_target.head[0] = std::byte{0x3A};
    blind_target.tail = bytesOf({1, 2, 3});
    ASSERT_FALSE(readRecordHeads(blind_base.head, blind_target.head).has_value());
    addEntryClasses(read_base, read_target);
    addEntryClasses(blind_base, blind_target);
    // Real agent records whose heads do not read.
    SnapshotRecords headless_base = read_base;
    headless_base.head.resize(13);

    for (AgentEntryCoding c : k_codings) {
        SCOPED_TRACE(static_cast<int>(c));
        EXPECT_EQ(assembledDelta(read_base, read_target, c),
                  encodeRecordDelta(read_base, read_target, c));
        EXPECT_EQ(assembledDelta(blind_base, blind_target, c),
                  encodeRecordDelta(blind_base, blind_target, c));
        EXPECT_EQ(assembledDelta(headless_base, read_target, c),
                  encodeRecordDelta(headless_base, read_target, c));
        EXPECT_EQ(assembledDelta(SnapshotRecords{}, read_target, c),
                  encodeRecordDelta(SnapshotRecords{}, read_target, c));
    }
}

/// A base and a target whose agents are coded by fields or stored whole.
struct AgentEntryCase {
    char const* name;
    SnapshotRecords base;
    SnapshotRecords target;
};

/// Stepped network records with one agent equal to its base and one with a key of two varint
/// bytes: with everything there, without a base snapshot, with a base lacking agents, and with
/// either head too short to read.
std::vector<AgentEntryCase> agentEntryCases() {
    std::vector<SnapshotRecords> const steps = stepNet(10);
    SnapshotRecords base = steps[5];
    SnapshotRecords target = steps[10];
    auto& base_agents = section(base, RecordSection::k_agents);
    auto& target_agents = section(target, RecordSection::k_agents);
    target_agents[1].bytes = base_agents[1].bytes;
    base_agents[2].key = target_agents[2].key = 300;
    SnapshotRecords lacking = base;
    section(lacking, RecordSection::k_agents).resize(2);
    SnapshotRecords headless_base = base;
    headless_base.head.resize(13);
    SnapshotRecords headless_target = target;
    headless_target.head.resize(13);
    return {{"both heads", base, target},
            {"no base snapshot", SnapshotRecords{}, target},
            {"a base lacking agents", lacking, target},
            {"a base head that does not read", headless_base, target},
            {"a target head that does not read", base, headless_target}};
}

TEST(AgentEntryCodingTest, AnAgentEntryIsItsKeyThenTheAgentBodyOfTheSameInputs) {
    for (AgentEntryCase const& c : agentEntryCases()) {
        SCOPED_TRACE(c.name);
        std::optional<SnapshotHead> const base_head = readSnapshotHead(c.base.head);
        std::optional<SnapshotHead> const target_head = readSnapshotHead(c.target.head);
        Bytes want;
        appendRecordBody(want, c.base.head, c.target.head);
        for (std::size_t s = 0; s < k_record_section_count; ++s) {
            want = cat({want, varint(c.target.sections[s].size())});
            for (SnapshotRecord const& r : c.target.sections[s]) {
                SnapshotRecord const* const b = firstWithKey(c.base.sections[s], r.key);
                if (static_cast<RecordSection>(s) != RecordSection::k_agents) {
                    appendRecordEntry(want, static_cast<RecordSection>(s), b, r,
                                      AgentEntryCoding::k_bytes, std::nullopt);
                    continue;
                }
                std::optional<std::span<std::byte const>> base_bytes;
                if (b != nullptr) base_bytes = b->bytes;
                want = cat({want, varint(r.key)});
                appendAgentBody(want, base_bytes, r.bytes, base_head, target_head);
            }
        }
        appendRecordBody(want, c.base.tail, c.target.tail);
        Bytes const delta = encodeRecordDelta(c.base, c.target, AgentEntryCoding::k_fields);
        EXPECT_EQ(delta, want);
        EXPECT_EQ(decodeRecordDelta(c.base, delta, AgentEntryCoding::k_fields), c.target);
    }
}

TEST(RecordEntryTest, AnEntryIsAppendedAndDoesNotReadTheBasesKey) {
    SnapshotRecord const target = rec(300, filled(20, 0x41));
    SnapshotRecord const base = rec(300, filled(18, 0x41));
    SnapshotRecord const other_key = rec(7, filled(18, 0x41));
    for (AgentEntryCoding c : k_codings) {
        Bytes alone;
        appendRecordEntry(alone, RecordSection::k_agents, &base, target, c, std::nullopt);
        Bytes after = bytesOf({9, 8});
        appendRecordEntry(after, RecordSection::k_agents, &other_key, target, c, std::nullopt);
        EXPECT_EQ(after, cat({bytesOf({9, 8}), alone}));
    }
}

TEST(RecordEntryTest, HeadsMatterOnlyForAgentsUnderFieldCoding) {
    std::vector<SnapshotRecords> const steps = stepNet(10);
    std::optional<RecordHeads> const heads = readRecordHeads(steps[5].head, steps[10].head);
    ASSERT_TRUE(heads.has_value());
    SnapshotRecord const& base = steps[5].sections[0].at(0);
    SnapshotRecord const& target = steps[10].sections[0].at(0);
    ASSERT_NE(base, target);
    auto entry = [&](RecordSection s, AgentEntryCoding c, std::optional<RecordHeads> const& h) {
        Bytes out;
        appendRecordEntry(out, s, &base, target, c, h);
        return out;
    };
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        auto const section_of = static_cast<RecordSection>(s);
        EXPECT_EQ(entry(section_of, AgentEntryCoding::k_bytes, heads),
                  entry(section_of, AgentEntryCoding::k_bytes, std::nullopt));
        if (section_of == RecordSection::k_agents) continue;
        EXPECT_EQ(entry(section_of, AgentEntryCoding::k_fields, heads),
                  entry(section_of, AgentEntryCoding::k_bytes, std::nullopt));
    }
    EXPECT_NE(entry(RecordSection::k_agents, AgentEntryCoding::k_fields, heads),
              entry(RecordSection::k_agents, AgentEntryCoding::k_fields, std::nullopt));
}

TEST(RecordEntryTest, AnEqualBodyIsOneZeroByte) {
    for (Bytes const& same : {Bytes{}, bytesOf({5}), filled(200, 0x11)}) {
        Bytes out = bytesOf({7});
        appendRecordBody(out, same, same);
        EXPECT_EQ(out, bytesOf({7, 0})) << same.size();
    }
}

TEST(RecordEntryTest, HeadsNeedTheTargetsAndHoldTheBasesWhenItReads) {
    WorldState w = makeCrowd();
    Bytes const base = snapshotRecords(w, k_without_rounds).head;
    w.tick = tickFromNanos(50 * k_test_tick_ns);
    Bytes const target = snapshotRecords(w, k_net).head;
    auto cut = [](Bytes head, std::size_t n) {
        head.resize(n);
        return head;
    };
    EXPECT_FALSE(readRecordHeads(base, cut(target, 13)).has_value());
    EXPECT_FALSE(readRecordHeads(base, {}).has_value());
    EXPECT_FALSE(readRecordHeads({}, {}).has_value());
    for (Bytes const& unreadable : {Bytes{}, cut(base, 13)}) {
        std::optional<RecordHeads> const heads = readRecordHeads(unreadable, target);
        ASSERT_TRUE(heads.has_value()) << unreadable.size();
        EXPECT_FALSE(heads->base.has_value()) << unreadable.size();
        EXPECT_EQ(heads->target, readSnapshotHead(target)) << unreadable.size();
    }
    for (std::optional<RecordHeads> const& heads :
         {readRecordHeads(base, target), readRecordHeads(cut(base, 14), cut(target, 14))}) {
        ASSERT_TRUE(heads.has_value());
        ASSERT_TRUE(heads->base.has_value());
        EXPECT_EQ(heads->base, readSnapshotHead(base));
        EXPECT_EQ(heads->target, readSnapshotHead(target));
    }
}

// ---- The limits of k_fields ----

/// As many copies of `target`'s one agent as the rebuilt limit holds decode; one more throws.
void expectRebuiltLimit(SnapshotRecords const& base, SnapshotRecords target) {
    auto& agents = section(target, RecordSection::k_agents);
    ASSERT_EQ(agents.size(), 1U);
    SnapshotRecord const agent = agents[0];
    std::size_t const fit =
        (k_max_rebuilt_snapshot_bytes - target.head.size() - target.tail.size()) /
        (agent.bytes.size() + k_record_object_charge);
    agents.assign(fit, agent);
    Bytes const fits = encodeRecordDelta(base, target, AgentEntryCoding::k_fields);
    EXPECT_TRUE(decodeRecordDelta(base, fits, AgentEntryCoding::k_fields) == target);
    agents.push_back(agent);
    Bytes const over = encodeRecordDelta(base, target, AgentEntryCoding::k_fields);
    EXPECT_THROW((void)decodeRecordDelta(base, over, AgentEntryCoding::k_fields),
                 std::runtime_error);
}

TEST(AgentEntryCodingTest, AgentsCodedByFieldsCountAgainstTheRebuiltLimit) {
    std::vector<SnapshotRecords> const steps = stepNet(10);
    SnapshotRecords target;
    target.head = steps[10].head;
    section(target, RecordSection::k_agents) = {steps[10].sections[0].at(0)};
    ASSERT_NE(target.sections[0][0], steps[5].sections[0].at(0));
    expectRebuiltLimit(steps[5], target);
    expectRebuiltLimit(SnapshotRecords{}, target);
}

TEST(AgentEntryCodingTest, AgentsStoredWholeCountAgainstTheRebuiltLimit) {
    SnapshotRecords target;
    section(target, RecordSection::k_agents) = {rec(1, filled(1000, 0x5A))};
    expectRebuiltLimit(SnapshotRecords{}, target);
}

/// A k_fields delta of one agent record of `len` bytes stored whole, without heads or a base: the
/// body of agent_entry.hpp's format, its stream taken from the body of an empty record.
Bytes storedAgentDelta(std::size_t len) {
    Bytes stream;
    appendAgentBody(stream, std::nullopt, {}, std::nullopt, std::nullopt);
    stream.pop_back();
    return cat({bytesOf({0, 1, 7}), stream, varint(len), filled(len, 0x5A), filled(6, 0)});
}

TEST(AgentEntryCodingTest, AStoredAgentOfTheMaximumLengthDecodesAndOneByteMoreThrows) {
    SnapshotRecords target;
    section(target, RecordSection::k_agents) = {rec(7, filled(k_max_record_bytes, 0x5A))};
    Bytes const longest = storedAgentDelta(k_max_record_bytes);
    EXPECT_TRUE(encodeRecordDelta(SnapshotRecords{}, target, AgentEntryCoding::k_fields) ==
                longest);
    EXPECT_TRUE(decodeRecordDelta(SnapshotRecords{}, longest, AgentEntryCoding::k_fields) ==
                target);
    EXPECT_THROW(
        (void)decodeRecordDelta(SnapshotRecords{}, storedAgentDelta(k_max_record_bytes + 1),
                                AgentEntryCoding::k_fields),
        std::runtime_error);
}

// ---- Hostile input under k_fields ----

/// Whether `delta` decodes against `base` under `coding`, within the rebuilt limit; false when it
/// throws std::runtime_error. Any other exception fails the test.
bool returnsRecords(SnapshotRecords const& base, Bytes const& delta, AgentEntryCoding coding) {
    try {
        SnapshotRecords const got = decodeRecordDelta(base, delta, coding);
        std::size_t rebuilt = got.head.size() + got.tail.size();
        for (auto const& records : got.sections) {
            for (SnapshotRecord const& r : records)
                rebuilt += r.bytes.size() + k_record_object_charge;
        }
        EXPECT_LE(rebuilt, k_max_rebuilt_snapshot_bytes);
        return true;
    } catch (std::runtime_error const&) {
        return false;
    }
}

TEST(AgentEntryHostileTest, FlippedBitsThrowRuntimeErrorOrReturnRecords) {
    std::vector<SnapshotRecords> const steps = stepNet(10);
    std::mt19937_64 rng(1);
    for (SnapshotRecords const& base : {steps[5], SnapshotRecords{}}) {
        Bytes const delta = encodeRecordDelta(base, steps[10], AgentEntryCoding::k_fields);
        int returned = 0;
        for (int i = 0; i < 4000; ++i) {
            Bytes altered = delta;
            for (std::uint64_t flips = 1 + rng() % 8; flips > 0; --flips)
                altered[rng() % altered.size()] ^= std::byte{1} << (rng() % 8);
            if (returnsRecords(base, altered, AgentEntryCoding::k_fields)) ++returned;
        }
        EXPECT_GT(returned, 0) << "no altered delta reached the end of the decoder";
    }
}

TEST(AgentEntryHostileTest, ADeltaCutShortAtAnyOffsetThrows) {
    std::vector<SnapshotRecords> const steps = stepNet(10);
    for (SnapshotRecords const& base : {steps[5], SnapshotRecords{}}) {
        Bytes const delta = encodeRecordDelta(base, steps[10], AgentEntryCoding::k_fields);
        for (std::size_t n = 0; n < delta.size(); ++n) {
            Bytes const cut(delta.begin(), delta.begin() + static_cast<std::ptrdiff_t>(n));
            EXPECT_THROW((void)decodeRecordDelta(base, cut, AgentEntryCoding::k_fields),
                         std::runtime_error)
                << n;
        }
    }
}

TEST(AgentEntryHostileTest, AnotherBaseThrowsRuntimeErrorOrReturnsRecords) {
    std::vector<SnapshotRecords> const steps = stepNet(10);
    std::vector<SnapshotRecords> others = steps;
    others.push_back({});
    SnapshotRecords headless = steps[5];
    headless.head.resize(13);
    others.push_back(headless);
    std::mt19937_64 rng(2);
    for (int i = 0; i < 300; ++i) {
        SnapshotRecords other = steps[rng() % steps.size()];
        auto& agents = section(other, RecordSection::k_agents);
        for (SnapshotRecord& agent : agents) {
            std::swap(agent.bytes, agents[rng() % agents.size()].bytes);
            if (rng() % 4 == 0) agent.bytes.resize(rng() % (2 * agent.bytes.size() + 1));
            if (rng() % 4 == 0 && !agent.bytes.empty())
                agent.bytes[rng() % agent.bytes.size()] ^= std::byte{1} << (rng() % 8);
        }
        others.push_back(other);
    }
    Bytes const delta = encodeRecordDelta(steps[5], steps[10], AgentEntryCoding::k_fields);
    int returned = 0;
    for (SnapshotRecords const& other : others) {
        if (returnsRecords(other, delta, AgentEntryCoding::k_fields)) ++returned;
    }
    EXPECT_GT(returned, 0);
}

TEST(AgentEntryHostileTest, DecodingWithTheOtherCodingThrowsRuntimeErrorOrReturnsRecords) {
    std::vector<SnapshotRecords> const steps = stepNet(5);
    SnapshotRecords generic = handMade();
    section(generic, RecordSection::k_agents)[1].bytes[7] = std::byte{0x01};
    for (AgentEntryCoding enc : k_codings) {
        AgentEntryCoding const dec = enc == AgentEntryCoding::k_bytes ? AgentEntryCoding::k_fields
                                                                      : AgentEntryCoding::k_bytes;
        (void)returnsRecords(steps[1], encodeRecordDelta(steps[1], steps[5], enc), dec);
        (void)returnsRecords(handMade(), encodeRecordDelta(handMade(), generic, enc), dec);
        (void)returnsRecords(SnapshotRecords{}, encodeRecordDelta(SnapshotRecords{}, steps[5], enc),
                             dec);
    }
}

// Smoke: four agents on the flat map, network sections, ticks 10 and 15: k_fields round-trips
// and is smaller than k_bytes.
TEST(AgentEntryCodingTest, FourMovingAgentsAreSmallerUnderFieldCoding) {
    GameMap const map = makeFlatMap();
    WorldState w;
    for (std::uint64_t id = 1; id <= 4; ++id) {
        w.agents.push_back(makeAgent(static_cast<double>(id) * 2000.0, 3000.0, id));
    }
    SnapshotRecords b;
    SnapshotRecords t;
    for (int tick = 1; tick <= 15; ++tick) {
        WorldInput in;
        in.agent_inputs.push_back(egoInput(tick));
        for (int i = 0; i < 3; ++i) in.agent_inputs.push_back(botInput(tick));
        w = stepWorld(w, in, map);
        if (tick == 10) b = snapshotRecords(w, k_net, nullptr, 1);
        if (tick == 15) t = snapshotRecords(w, k_net, nullptr, 1);
    }
    Bytes const fields = encodeRecordDelta(b, t, AgentEntryCoding::k_fields);
    EXPECT_EQ(decodeRecordDelta(b, fields, AgentEntryCoding::k_fields), t);
    EXPECT_LT(fields.size(), encodeRecordDelta(b, t, AgentEntryCoding::k_bytes).size());
}

// ---- spawn-keyed sections across a removal ----

/// A world whose explosions and rubber patches sit at distinct spawn ticks, one shared.
WorldState blastWorld() {
    WorldState w;
    w.tick = tickFromNanos(2'000'000'000);
    Explosion e;
    e.source_weapon = weapon::WeaponType::k_boom_blaster;
    RubberPatch rp;
    for (std::int64_t i : {0, 1, 1, 2}) {
        e.spawn_timestamp = tickFromNanos(1'000'000'000 + i * 50'000'000);
        e.position = Vec3Point<ExactLength>{(100 + 7 * i) * mm, 20 * mm, 30 * mm};
        w.explosions.push_back(e);
        e.position.y += 1 * mm;
        rp.spawn_tick = e.spawn_timestamp;
        rp.center = Vec3Point<ExactLength>{(5 + i) * mm, 2 * mm, 3 * mm};
        w.rubber_patches.push_back(rp);
    }
    return w;
}

TEST(RecordDeltaTest, SurvivorsOfARemovedFirstExplosionOrPatchMatchTheirBaseRecords) {
    SnapshotSections const mask = SnapshotSections::k_full | SnapshotSections::k_per_viewer |
                                  SnapshotSections::k_expiry_ticks;
    WorldState const before = blastWorld();
    SnapshotRecords const base = snapshotRecords(before, mask);
    for (RecordSection removed : {RecordSection::k_explosions, RecordSection::k_rubber_patches}) {
        WorldState after = before;
        if (removed == RecordSection::k_explosions) {
            after.explosions.erase(after.explosions.begin());
        } else {
            after.rubber_patches.erase(after.rubber_patches.begin());
        }
        SnapshotRecords const target = snapshotRecords(after, mask);
        for (RecordSection s : {RecordSection::k_explosions, RecordSection::k_rubber_patches}) {
            std::vector<SnapshotRecord> const& b = base.sections[static_cast<std::size_t>(s)];
            for (SnapshotRecord const& survivor : target.sections[static_cast<std::size_t>(s)]) {
                auto const first = std::find_if(b.begin(), b.end(), [&](SnapshotRecord const& r) {
                    return r.key == survivor.key;
                });
                ASSERT_NE(first, b.end()) << "survivor key " << survivor.key << " not in base";
                EXPECT_EQ(first->bytes, survivor.bytes) << "survivor key " << survivor.key;
            }
        }
        for (AgentEntryCoding c : {AgentEntryCoding::k_bytes, AgentEntryCoding::k_fields}) {
            EXPECT_EQ(decodeRecordDelta(base, encodeRecordDelta(base, target, c), c), target)
                << static_cast<int>(removed);
        }
    }
}

}  // namespace
}  // namespace unbound
