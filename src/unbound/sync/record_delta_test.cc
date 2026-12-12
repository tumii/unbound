/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/record_delta.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/explosion.hpp"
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

constexpr SnapshotSections k_lean =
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

// Smoke: 32 moving agents, 5 ticks: exact, at most a quarter of the lean snapshot, and decoding
// against another tick's records stays memory-safe.
TEST(RecordDeltaTest, ThirtyTwoMovingAgentsFitAQuarterOfTheLeanSnapshot) {
    GameMap const map = makeFlatMap();
    WorldState w = makeCrowd();
    SnapshotRecords const before = snapshotRecords(w, k_lean);
    SnapshotRecords other_tick;
    for (int t = 1; t <= 5; ++t) {
        w = stepWorld(w, crowdInput(t), map);
        if (t == 2) other_tick = snapshotRecords(w, k_lean);
    }
    SnapshotRecords const after = snapshotRecords(w, k_lean);
    ASSERT_EQ(after.sections[0].size(), k_smoke_agents);
    std::size_t moved = 0;
    for (std::size_t i = 0; i < k_smoke_agents; ++i) {
        if (after.sections[0][i].bytes != before.sections[0][i].bytes) ++moved;
    }
    EXPECT_EQ(moved, k_smoke_agents);

    Bytes const delta = encodeRecordDelta(before, after);
    EXPECT_EQ(decodeRecordDelta(before, delta), after);
    EXPECT_LE(delta.size() * 4, serializeWorldState(w, k_lean).size());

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

std::size_t agentEntries(SnapshotRecords const& r) {
    return r.sections[static_cast<std::size_t>(RecordSection::k_agents)].size();
}

Bytes const& firstAgent(SnapshotRecords const& r) {
    return r.sections[static_cast<std::size_t>(RecordSection::k_agents)].at(0).bytes;
}

/// Round trip under both codings, k_bytes equal to the defaulted call, and the k_fields size
/// bound of at most one byte more per agent entry.
void expectRoundTripBoth(SnapshotRecords const& base, SnapshotRecords const& target) {
    for (AgentEntryCoding c : k_codings) {
        Bytes const delta = encodeRecordDelta(base, target, c);
        EXPECT_EQ(decodeRecordDelta(base, delta, c), target) << static_cast<int>(c);
        EXPECT_EQ(encodeRecordDelta(base, target, c), delta);  // deterministic
    }
    EXPECT_EQ(encodeRecordDelta(base, target, AgentEntryCoding::k_bytes),
              encodeRecordDelta(base, target));
    EXPECT_LE(
        encodeRecordDelta(base, target, AgentEntryCoding::k_fields).size(),
        encodeRecordDelta(base, target, AgentEntryCoding::k_bytes).size() + agentEntries(target));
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

TEST(AgentEntryCodingTest, WithHeadsThatDoNotReadAFieldsByteBodyCostsOneMoreFrom126Bytes) {
    auto target = [](std::size_t len) {
        SnapshotRecords t;
        section(t, RecordSection::k_agents) = {rec(1, filled(len, 0x5A))};
        return t;
    };
    auto cost = [&](std::size_t len, AgentEntryCoding c) {
        return encodeRecordDelta(SnapshotRecords{}, target(len), c).size();
    };
    EXPECT_EQ(cost(125, AgentEntryCoding::k_fields), cost(125, AgentEntryCoding::k_bytes));
    EXPECT_EQ(cost(126, AgentEntryCoding::k_fields), cost(126, AgentEntryCoding::k_bytes) + 1);
    expectRoundTripBoth(SnapshotRecords{}, target(125));
    expectRoundTripBoth(SnapshotRecords{}, target(126));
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

// ---- Prediction ----

static_assert(1'000'000'000 % k_physics_tick_ns == 0);
constexpr std::int64_t k_ticks_per_s = 1'000'000'000 / k_physics_tick_ns;
constexpr std::int64_t k_t0 = 50 * k_physics_tick_ns;
constexpr std::int64_t k_vel[3] = {1200, -700, 0};  // mm/s, multiples of 100
constexpr std::int64_t k_pos0[3] = {5000, -2500, 3000};

/// Agent 1 at `pos` (mm) with velocity k_vel and prev_position k_pos0.
PlayerState movingAgent(std::int64_t const (&pos)[3]) {
    PlayerState a = makeAgent(0.0, 0.0, 1);
    a.live.body.position = Vec3Point<ExactLength>{
        exactLengthFromMm(pos[0]), exactLengthFromMm(pos[1]), exactLengthFromMm(pos[2])};
    a.live.body.prev_position = Vec3Point<ExactLength>{
        exactLengthFromMm(k_pos0[0]), exactLengthFromMm(k_pos0[1]), exactLengthFromMm(k_pos0[2])};
    a.live.body.velocity =
        Vec3<ExactSpeed>{k_vel[0] * mm / s, k_vel[1] * mm / s, k_vel[2] * mm / s};
    return a;
}

SnapshotRecords recordsOf(PlayerState const& a, std::int64_t tick_ns) {
    WorldState w;
    w.tick = tickFromNanos(tick_ns);
    w.agents = {a};
    return snapshotRecords(w, S::k_agents_only);
}

/// The base agent moved by `travel_ticks` ticks of its velocity, at `tick_ns`.
SnapshotRecords movedBy(std::int64_t travel_ticks, std::int64_t tick_ns) {
    std::int64_t pos[3];
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_EQ(k_vel[i] * travel_ticks % k_ticks_per_s, 0);
        pos[i] = k_pos0[i] + k_vel[i] * travel_ticks / k_ticks_per_s;
    }
    return recordsOf(movingAgent(pos), tick_ns);
}

/// The k_fields cost of the agent entry of `target` beyond varint(key) + 1 marker byte, measured
/// against the same delta with the agent unmoved (marker 0) at the same tick.
std::size_t entryExtra(SnapshotRecords const& base, SnapshotRecords const& target,
                       std::int64_t tick_ns) {
    SnapshotRecords const unmoved = recordsOf(movingAgent(k_pos0), tick_ns);
    return encodeRecordDelta(base, target, AgentEntryCoding::k_fields).size() -
           encodeRecordDelta(base, unmoved, AgentEntryCoding::k_fields).size();
}

/// One token 0xF0 plus varint(|B| - 15): an all-zero residual of |B| bytes.
std::size_t allZeroResidualBytes(SnapshotRecords const& base) {
    return 1 + varint(firstAgent(base).size() - 15).size();
}

TEST(AgentEntryCodingTest, AnAgentMovingAtItsVelocityCostsAnAllZeroResidual) {
    SnapshotRecords const base = recordsOf(movingAgent(k_pos0), k_t0);
    ASSERT_GE(firstAgent(base).size(), 15u);
    for (std::int64_t k : {std::int64_t{1}, std::int64_t{5}, k_max_extrapolated_ticks}) {
        std::int64_t const tick = k_t0 + k * k_physics_tick_ns;
        SnapshotRecords const target = movedBy(k, tick);
        ASSERT_NE(target, recordsOf(movingAgent(k_pos0), tick));
        EXPECT_EQ(entryExtra(base, target, tick), allZeroResidualBytes(base)) << k;
        expectRoundTripBoth(base, target);
    }
}

TEST(AgentEntryCodingTest, OutsideThePredictionWindowTheMovedAgentCostsMore) {
    SnapshotRecords const base = recordsOf(movingAgent(k_pos0), k_t0);
    struct Case {
        char const* name;
        std::int64_t travel_ticks;
        std::int64_t tick_ns;
    };
    for (Case const& c : {
             Case{"k above the maximum", k_max_extrapolated_ticks + 1,
                  k_t0 + (k_max_extrapolated_ticks + 1) * k_physics_tick_ns},
             Case{"not a whole tick", 1, k_t0 + k_physics_tick_ns + 1},
             Case{"same tick", 1, k_t0},
             Case{"earlier tick", 1, k_t0 - k_physics_tick_ns},
         }) {
        SnapshotRecords const target = movedBy(c.travel_ticks, c.tick_ns);
        EXPECT_GT(entryExtra(base, target, c.tick_ns), allZeroResidualBytes(base)) << c.name;
        expectRoundTripBoth(base, target);
    }
}

TEST(AgentEntryCodingTest, FieldResidualsWrapAroundTheFieldWidth) {
    PlayerState a = movingAgent(k_pos0);
    a.live.slots.magazine_rounds[0] = 255;
    a.live.body.ski_normal.x = -32768.0 / k_attach_normal_scale;
    PlayerState b = a;
    b.live.slots.magazine_rounds[0] = 0;
    b.live.body.ski_normal.x = 32767.0 / k_attach_normal_scale;
    SnapshotRecords const base = recordsOf(a, k_t0);
    SnapshotRecords const target = recordsOf(b, k_t0 + k_physics_tick_ns);
    ASSERT_TRUE(agentRecordLayout(S::k_agents_only, firstAgent(base)).has_value());
    ASSERT_TRUE(agentRecordLayout(S::k_agents_only, firstAgent(target)).has_value());
    expectRoundTripBoth(base, target);
    expectRoundTripBoth(target, base);
}

/// Agent 1 at `pos` (mm) with velocity `vel` (mm/s) and prev_position k_pos0.
PlayerState agentAt(std::int64_t const (&pos)[3], std::int64_t const (&vel)[3]) {
    PlayerState a = movingAgent(pos);
    a.live.body.velocity = Vec3<ExactSpeed>{vel[0] * mm / s, vel[1] * mm / s, vel[2] * mm / s};
    return a;
}

/// The unsigned little-endian value of `f` in `r`.
std::uint64_t unsignedAt(Bytes const& r, WireField f) {
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < f.width; ++i) {
        v |= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(r.at(f.offset + i)))
             << (8 * i);
    }
    return v;
}

/// The w-byte two's complement value `v` (low 8w bits) sign-extended to 64 bits.
std::int64_t signExtended(std::uint64_t v, std::size_t w) {
    if (w == 8) return static_cast<std::int64_t>(v);
    std::uint64_t const sign = std::uint64_t{1} << (8 * w - 1);
    std::uint64_t const low = v & ((sign << 1) - 1);
    return static_cast<std::int64_t>((low ^ sign) - sign);
}

/// The k_fields residual image R of the first agent of `target` against the first agent of
/// `base` (one-agent k_agents_only records), computed from the header's prediction rule.
Bytes residualImage(SnapshotRecords const& base, SnapshotRecords const& target) {
    Bytes const& b = firstAgent(base);
    Bytes const& t = firstAgent(target);
    std::optional<AgentRecordLayout> const layout = agentRecordLayout(S::k_agents_only, b);
    std::optional<SnapshotHead> const bh = readSnapshotHead(base.head);
    std::optional<SnapshotHead> const th = readSnapshotHead(target.head);
    EXPECT_TRUE(layout.has_value() && bh.has_value() && th.has_value());
    if (!layout || !bh || !th) return {};
    EXPECT_EQ(agentRecordLayout(S::k_agents_only, t), layout);
    std::int64_t const dt = th->tick_ns - bh->tick_ns;
    std::int64_t const k = dt / k_physics_tick_ns;
    bool const extrapolates =
        dt > 0 && dt % k_physics_tick_ns == 0 && k <= k_max_extrapolated_ticks;
    Bytes r(b.size());
    for (std::size_t i = 0; i < layout->fields.size(); ++i) {
        WireField const f = layout->fields[i];
        std::uint64_t p = unsignedAt(b, f);
        if (i >= layout->position && i < layout->position + 3) {
            std::size_t const axis = i - layout->position;
            WireField const vf = layout->fields[layout->velocity + axis];
            std::int64_t const bv = static_cast<std::int64_t>(unsignedAt(b, vf));
            std::int64_t const tv = static_cast<std::int64_t>(unsignedAt(t, vf));
            if (extrapolates && std::abs(bv) <= k_max_wire_speed_mm_s &&
                std::abs(tv) <= k_max_wire_speed_mm_s) {
                p +=
                    static_cast<std::uint64_t>(((k - 1) * bv + (k + 1) * tv) / (2 * k_ticks_per_s));
            }
        }
        std::int64_t const d = signExtended(unsignedAt(t, f) - p, f.width);
        std::uint64_t const zz =
            (static_cast<std::uint64_t>(d) << 1) ^ static_cast<std::uint64_t>(d >> 63);
        for (std::size_t j = 0; j < f.width; ++j) {
            r[f.offset + j] = static_cast<std::byte>((zz >> (8 * j)) & 0xFF);
        }
    }
    return r;
}

/// The bytes of the canonical tokens writing `r` against an empty base (the header's grammar).
std::size_t canonicalTokenBytes(Bytes const& r) {
    std::size_t n = 0;
    std::size_t i = 0;
    while (i < r.size()) {
        std::size_t z = 0;
        while (i < r.size() && r[i] == std::byte{0}) ++z, ++i;
        std::size_t l = 0;
        while (i < r.size() && r[i] != std::byte{0}) ++l, ++i;
        n += 1 + (z >= 15 ? varint(z - 15).size() : 0) + (l >= 15 ? varint(l - 15).size() : 0) + l;
    }
    return n;
}

/// The k_fields cost of the agent entry of `target` beyond varint(key) + 1 marker byte: measured
/// against the same delta whose target agent equals `base`'s (marker 0) at the target's tick.
std::size_t entryExtraOver(SnapshotRecords const& base, PlayerState const& base_agent,
                           SnapshotRecords const& target, std::int64_t tick_ns) {
    SnapshotRecords const unchanged = recordsOf(base_agent, tick_ns);
    EXPECT_EQ(firstAgent(unchanged), firstAgent(base));
    return encodeRecordDelta(base, target, AgentEntryCoding::k_fields).size() -
           encodeRecordDelta(base, unchanged, AgentEntryCoding::k_fields).size();
}

TEST(AgentEntryCodingTest, WrappedFieldsOfAMovingAgentCostTheirZigzagResidualTokens) {
    constexpr std::int64_t k_k = 3;
    PlayerState a = movingAgent(k_pos0);
    a.live.slots.magazine_rounds[0] = 255;
    a.live.body.ski_normal.x = -32768.0 / k_attach_normal_scale;
    std::int64_t pos[3];
    for (std::size_t i = 0; i < 3; ++i) {
        ASSERT_EQ(k_vel[i] * k_k % k_ticks_per_s, 0);
        pos[i] = k_pos0[i] + k_vel[i] * k_k / k_ticks_per_s;
    }
    PlayerState b = movingAgent(pos);
    b.live.slots.magazine_rounds[0] = 0;
    b.live.body.ski_normal.x = 32767.0 / k_attach_normal_scale;
    std::int64_t const tick = k_t0 + k_k * k_physics_tick_ns;
    SnapshotRecords const base = recordsOf(a, k_t0);
    SnapshotRecords const target = recordsOf(b, tick);

    // The residual is zero except one u8 field holding zigzag(+1) = 2 and one 16-bit field holding
    // zigzag(-1) = 1, each in its field's low byte.
    Bytes const r = residualImage(base, target);
    std::optional<AgentRecordLayout> const layout =
        agentRecordLayout(S::k_agents_only, firstAgent(base));
    ASSERT_TRUE(layout.has_value());
    ASSERT_EQ(r.size(), firstAgent(base).size());
    std::vector<std::pair<std::size_t, std::uint64_t>> nonzero;  // (width, value)
    for (WireField const f : layout->fields) {
        if (std::uint64_t const v = unsignedAt(r, f); v != 0) nonzero.emplace_back(f.width, v);
    }
    std::vector<std::pair<std::size_t, std::uint64_t>> const expected{{1, 2}, {2, 1}};
    std::ranges::sort(nonzero);
    EXPECT_EQ(nonzero, expected);

    EXPECT_EQ(entryExtraOver(base, a, target, tick), canonicalTokenBytes(r));
    expectRoundTripBoth(base, target);
}

TEST(AgentEntryCodingTest, AVelocityChangingLinearlyLeavesOnlyTheVelocityResidual) {
    constexpr std::int64_t k_k = 5;
    constexpr std::int64_t k_v_base[3] = {1200, -600, 0};  // mm/s, multiples of 200
    constexpr std::int64_t k_v_target[3] = {1800, 400, -1000};
    auto travelled = [&](std::int64_t w_base, std::int64_t w_target, std::int64_t (&out)[3]) {
        for (std::size_t i = 0; i < 3; ++i) {
            std::int64_t const num = w_base * k_v_base[i] + w_target * k_v_target[i];
            EXPECT_EQ(num % (2 * k_ticks_per_s), 0);
            out[i] = k_pos0[i] + num / (2 * k_ticks_per_s);
        }
    };
    std::int64_t linear[3];
    travelled(k_k - 1, k_k + 1, linear);
    std::int64_t swapped[3];
    travelled(k_k + 1, k_k - 1, swapped);
    PlayerState const a = agentAt(k_pos0, k_v_base);
    std::int64_t const tick = k_t0 + k_k * k_physics_tick_ns;
    SnapshotRecords const base = recordsOf(a, k_t0);
    SnapshotRecords const target = recordsOf(agentAt(linear, k_v_target), tick);
    SnapshotRecords const other = recordsOf(agentAt(swapped, k_v_target), tick);
    ASSERT_GE(firstAgent(base).size(), 15u);

    // The positions are predicted exactly: the residual is zero except the three velocity fields
    // (a velocity's prediction is the base's value), and the entry costs that residual's tokens.
    Bytes const r = residualImage(base, target);
    std::optional<AgentRecordLayout> const layout =
        agentRecordLayout(S::k_agents_only, firstAgent(base));
    ASSERT_TRUE(layout.has_value());
    ASSERT_EQ(r.size(), firstAgent(base).size());
    for (std::size_t i = 0; i < layout->fields.size(); ++i) {
        bool const is_velocity = i >= layout->velocity && i < layout->velocity + 3;
        EXPECT_EQ(unsignedAt(r, layout->fields[i]) != 0, is_velocity) << "field " << i;
    }
    std::size_t const extra = entryExtraOver(base, a, target, tick);
    EXPECT_EQ(extra, canonicalTokenBytes(r));
    EXPECT_GT(entryExtraOver(base, a, other, tick), extra);
    expectRoundTripBoth(base, target);
    expectRoundTripBoth(base, other);
}

// ---- k_fields decoder rejects ----

/// A delta: head marker 0, `count` agent entries under `key` with marker 1 and `tokens`, the
/// other sections empty, tail marker 0.
Bytes markerOneDelta(std::uint64_t key, Bytes const& tokens, std::size_t count = 1) {
    Bytes delta = cat({bytesOf({0}), varint(count)});
    for (std::size_t i = 0; i < count; ++i) {
        Bytes const k = varint(key);
        delta.insert(delta.end(), k.begin(), k.end());
        delta.push_back(std::byte{1});
        delta.insert(delta.end(), tokens.begin(), tokens.end());
    }
    return cat({delta, filled(5, 0), bytesOf({0})});
}

/// An all-zero residual of `len` >= 15 bytes as one zero-run token.
Bytes zeroResidual(std::size_t len) { return cat({bytesOf({0xF0}), varint(len - 15)}); }

void expectFieldsThrow(SnapshotRecords const& base, Bytes const& delta) {
    EXPECT_THROW((void)decodeRecordDelta(base, delta, AgentEntryCoding::k_fields),
                 std::runtime_error);
}

TEST(AgentEntryCodingTest, AnAllZeroFieldBodyOnTheSameHeadRebuildsTheBase) {
    SnapshotRecords const base = recordsOf(movingAgent(k_pos0), k_t0);
    EXPECT_EQ(decodeRecordDelta(base, markerOneDelta(1, zeroResidual(firstAgent(base).size())),
                                AgentEntryCoding::k_fields),
              base);
}

TEST(AgentEntryCodingTest, MarkerOneWithoutABaseRecordThrows) {
    SnapshotRecords const base = recordsOf(movingAgent(k_pos0), k_t0);
    expectFieldsThrow(base, markerOneDelta(2, zeroResidual(firstAgent(base).size())));
}

TEST(AgentEntryCodingTest, MarkerOneWithAThirteenByteBaseHeadThrows) {
    SnapshotRecords base = recordsOf(movingAgent(k_pos0), k_t0);
    base.head.resize(13);
    expectFieldsThrow(base, markerOneDelta(1, zeroResidual(firstAgent(base).size())));
}

TEST(AgentEntryCodingTest, MarkerOneOnABaseRecordWithoutALayoutThrows) {
    SnapshotRecords base = recordsOf(movingAgent(k_pos0), k_t0);
    section(base, RecordSection::k_agents).at(0).bytes = bytesOf({0});
    expectFieldsThrow(base, markerOneDelta(1, bytesOf({0x10})));
}

TEST(AgentEntryCodingTest, MarkerOneTokensRunningPastTheBaseRecordThrow) {
    SnapshotRecords const base = recordsOf(movingAgent(k_pos0), k_t0);
    std::size_t const b_len = firstAgent(base).size();
    expectFieldsThrow(base, markerOneDelta(1, zeroResidual(b_len + 1)));
    expectFieldsThrow(base,
                      markerOneDelta(1, cat({zeroResidual(b_len - 1), bytesOf({0x02, 1, 1})})));
}

TEST(AgentEntryCodingTest, MarkerOneEntriesOverTheRebuiltBudgetThrow) {
    SnapshotRecords const base = recordsOf(movingAgent(k_pos0), k_t0);
    std::size_t const b_len = firstAgent(base).size();
    std::size_t const over = k_max_rebuilt_snapshot_bytes / (b_len + k_record_object_charge) + 1;
    EXPECT_EQ(agentEntries(decodeRecordDelta(base, markerOneDelta(1, zeroResidual(b_len), 4),
                                             AgentEntryCoding::k_fields)),
              4u);
    expectFieldsThrow(base, markerOneDelta(1, zeroResidual(b_len), over));
}

TEST(AgentEntryCodingTest, DecodingWithTheOtherCodingThrowsOnlyRuntimeError) {
    std::vector<SnapshotRecords> const steps = stepNet(5);
    for (AgentEntryCoding enc : k_codings) {
        Bytes const delta = encodeRecordDelta(steps[1], steps[5], enc);
        AgentEntryCoding const dec = enc == AgentEntryCoding::k_bytes ? AgentEntryCoding::k_fields
                                                                      : AgentEntryCoding::k_bytes;
        try {
            (void)decodeRecordDelta(steps[1], delta, dec);
        } catch (std::runtime_error const&) {
            SUCCEED();
        }
    }
}

// A delta with at least one non-zero agent marker, decoded with the other coding, throws or
// gives records unequal to the target: field bodies (a moving agent), byte bodies (generic
// records whose heads do not read) and stepped network records, each encoded both ways.
TEST(AgentEntryCodingTest, AChangedAgentDecodedWithTheOtherCodingThrowsOrDiffers) {
    std::int64_t moved[3];
    for (std::size_t i = 0; i < 3; ++i) moved[i] = k_pos0[i] + k_vel[i] / k_ticks_per_s;
    SnapshotRecords const moving_base = recordsOf(movingAgent(k_pos0), k_t0);
    SnapshotRecords const moving_target = recordsOf(movingAgent(moved), k_t0 + k_physics_tick_ns);
    SnapshotRecords const generic_base = handMade();
    SnapshotRecords generic_target = handMade();
    section(generic_target, RecordSection::k_agents)[1].bytes[7] = std::byte{0x01};
    std::vector<SnapshotRecords> const steps = stepNet(5);

    struct Pair {
        char const* name;
        SnapshotRecords const& base;
        SnapshotRecords const& target;
    };
    for (Pair const& p : {Pair{"moving agent", moving_base, moving_target},
                          Pair{"generic records", generic_base, generic_target},
                          Pair{"stepped network", steps[1], steps[5]}}) {
        ASSERT_NE(p.base.sections[0], p.target.sections[0]) << p.name;
        for (AgentEntryCoding enc : k_codings) {
            AgentEntryCoding const dec = enc == AgentEntryCoding::k_bytes
                                             ? AgentEntryCoding::k_fields
                                             : AgentEntryCoding::k_bytes;
            Bytes const delta = encodeRecordDelta(p.base, p.target, enc);
            try {
                EXPECT_NE(decodeRecordDelta(p.base, delta, dec), p.target)
                    << p.name << " encoded with " << static_cast<int>(enc);
            } catch (std::runtime_error const&) {
                SUCCEED();
            }
        }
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

// ---- Memo overload ----

/// Encodes with `memo` and expects the memo-less result under the same coding.
void expectMemoEqual(SnapshotRecords const& base, SnapshotRecords const& target, AgentEntryCoding c,
                     RecordDeltaMemo& memo) {
    EXPECT_EQ(encodeRecordDelta(base, target, c, memo), encodeRecordDelta(base, target, c))
        << static_cast<int>(c);
}

std::size_t allEntries(SnapshotRecords const& r) {
    std::size_t n = 0;
    for (auto const& s : r.sections) n += s.size();
    return n;
}

/// `r` with its head replaced by `head_of`'s head.
SnapshotRecords withHeadOf(SnapshotRecords r, SnapshotRecords const& head_of) {
    r.head = head_of.head;
    return r;
}

/// `r` with one extra flag and one extra deployable record, so non-agent sections are present.
SnapshotRecords withNonAgents(SnapshotRecords r) {
    section(r, RecordSection::k_flags).push_back(rec(0, filled(10, 0x66)));
    section(r, RecordSection::k_deployables).push_back(rec(77, filled(12, 0x55)));
    return r;
}

TEST(RecordDeltaMemoTest, AFreshOrClearedMemoIsEmpty) {
    RecordDeltaMemo memo;
    EXPECT_EQ(memo.size(), 0u);
    std::vector<SnapshotRecords> const steps = stepNet(2);
    (void)encodeRecordDelta(steps[1], steps[2], AgentEntryCoding::k_fields, memo);
    ASSERT_GT(memo.size(), 0u);
    memo.clear();
    EXPECT_EQ(memo.size(), 0u);
}

TEST(RecordDeltaMemoTest, ASequenceOfCallsOnOneMemoEqualsTheMemoLessCalls) {
    GameMap const map = makeFlatMap();
    WorldState w = makeCrowd();
    std::vector<WorldState> worlds{w};
    for (int t = 1; t <= 6; ++t) {
        w = stepWorld(w, crowdInput(t), map);
        worlds.push_back(w);
    }
    auto net = [&](std::size_t tick, std::uint64_t owner) {
        return snapshotRecords(worlds[tick], k_net, nullptr, owner);
    };
    SnapshotRecords const base = net(3, 1);
    SnapshotRecords const target = net(6, 1);

    RecordDeltaMemo memo;
    for (AgentEntryCoding c : k_codings) {
        SCOPED_TRACE(static_cast<int>(c));
        // The same inputs twice.
        expectMemoEqual(base, target, c, memo);
        expectMemoEqual(base, target, c, memo);
        // The same public records with another viewer's owner record.
        expectMemoEqual(net(3, 2), net(6, 2), c, memo);
        expectMemoEqual(base, target, c, memo);
        // Only the base head's tick changed.
        SnapshotRecords const retimed = withHeadOf(base, net(2, 1));
        ASSERT_NE(retimed.head, base.head);
        expectMemoEqual(retimed, target, c, memo);
        expectMemoEqual(base, target, c, memo);
        // Only the target head's sections changed (lean against full).
        SnapshotRecords const lean_head = withHeadOf(
            target,
            snapshotRecords(worlds[6], k_lean | S::k_per_viewer | S::k_expiry_ticks, nullptr, 1));
        ASSERT_NE(lean_head.head, target.head);
        expectMemoEqual(base, lean_head, c, memo);
        expectMemoEqual(base, target, c, memo);
        // A target key absent from the base.
        SnapshotRecords added = target;
        section(added, RecordSection::k_agents).push_back(rec(1000, firstAgent(target)));
        expectMemoEqual(base, added, c, memo);
        // A base with two records under one key: the first is the base.
        SnapshotRecords doubled = base;
        auto& agents = section(doubled, RecordSection::k_agents);
        agents.insert(agents.begin(), rec(agents[2].key, agents[5].bytes));
        expectMemoEqual(doubled, target, c, memo);
        expectMemoEqual(base, target, c, memo);
        // Generic records whose heads do not read.
        SnapshotRecords changed = handMade();
        section(changed, RecordSection::k_agents)[1].bytes[7] = std::byte{0x01};
        expectMemoEqual(handMade(), changed, c, memo);
        expectMemoEqual(handMade(), handMade(), c, memo);
        expectMemoEqual(SnapshotRecords{}, changed, c, memo);
    }
    // The same inputs with k_bytes, then k_fields, on one fresh memo.
    RecordDeltaMemo fresh;
    expectMemoEqual(base, target, AgentEntryCoding::k_bytes, fresh);
    expectMemoEqual(base, target, AgentEntryCoding::k_fields, fresh);
}

TEST(RecordDeltaMemoTest, OneCallRemembersEachDistinctTargetEntry) {
    SnapshotRecords const base = handMade();
    SnapshotRecords target = handMade();
    section(target, RecordSection::k_agents)[0].bytes[0] = std::byte{0x01};
    RecordDeltaMemo memo;
    (void)encodeRecordDelta(base, target, AgentEntryCoding::k_bytes, memo);
    EXPECT_EQ(memo.size(), allEntries(target));
}

TEST(RecordDeltaMemoTest, TwoIdenticalTargetEntriesInOneCallAreRememberedOnce) {
    SnapshotRecords target;
    section(target, RecordSection::k_flags) = {rec(4, filled(3, 0x31)), rec(4, filled(3, 0x31)),
                                               rec(5, filled(3, 0x31))};
    RecordDeltaMemo memo;
    expectMemoEqual(SnapshotRecords{}, target, AgentEntryCoding::k_bytes, memo);
    EXPECT_EQ(memo.size(), 2u);
}

TEST(RecordDeltaMemoTest, RepeatingTheIdenticalCallLeavesTheSizeUnchanged) {
    std::vector<SnapshotRecords> const steps = stepNet(3);
    RecordDeltaMemo memo;
    (void)encodeRecordDelta(steps[1], steps[3], AgentEntryCoding::k_fields, memo);
    std::size_t const after_one = memo.size();
    (void)encodeRecordDelta(steps[1], steps[3], AgentEntryCoding::k_fields, memo);
    EXPECT_EQ(memo.size(), after_one);
}

TEST(RecordDeltaMemoTest, ACallDifferingInOneAgentRecordAddsOne) {
    std::vector<SnapshotRecords> const steps = stepNet(3);
    RecordDeltaMemo memo;
    (void)encodeRecordDelta(steps[1], steps[3], AgentEntryCoding::k_fields, memo);
    std::size_t const after_one = memo.size();
    SnapshotRecords other = steps[3];
    section(other, RecordSection::k_agents)[4].bytes.back() ^= std::byte{0x01};
    expectMemoEqual(steps[1], other, AgentEntryCoding::k_fields, memo);
    EXPECT_EQ(memo.size(), after_one + 1);
}

TEST(RecordDeltaMemoTest, ACallDifferingOnlyInTheBaseHeadTickAddsOnePerAgentEntry) {
    std::vector<SnapshotRecords> const steps = stepNet(3);
    SnapshotRecords const base = withNonAgents(steps[2]);
    SnapshotRecords const target = withNonAgents(steps[3]);
    RecordDeltaMemo memo;
    (void)encodeRecordDelta(base, target, AgentEntryCoding::k_fields, memo);
    std::size_t const after_one = memo.size();
    SnapshotRecords const retimed = withHeadOf(base, steps[1]);
    ASSERT_NE(retimed.head, base.head);
    expectMemoEqual(retimed, target, AgentEntryCoding::k_fields, memo);
    EXPECT_EQ(memo.size(), after_one + agentEntries(target));
}

TEST(RecordDeltaMemoTest, TargetsDifferingOnlyInNonLayoutSectionBitsShareEveryAgentEntry) {
    std::vector<SnapshotRecords> const steps = stepNet(3);
    SnapshotRecords const base = withNonAgents(steps[2]);
    SnapshotRecords const full = withNonAgents(steps[3]);
    SnapshotRecords const lean =
        narrowedRecords(full, S::k_deployables | S::k_per_viewer | S::k_expiry_ticks);
    ASSERT_NE(lean.head, full.head);
    for (AgentEntryCoding c : k_codings) {
        SCOPED_TRACE(static_cast<int>(c));
        RecordDeltaMemo memo;
        expectMemoEqual(base, full, c, memo);
        std::size_t const after_full = memo.size();
        expectMemoEqual(base, lean, c, memo);
        EXPECT_EQ(memo.size(), after_full);
        // A base sent lean instead of full shares them too.
        expectMemoEqual(
            narrowedRecords(base, S::k_deployables | S::k_per_viewer | S::k_expiry_ticks), lean, c,
            memo);
        EXPECT_EQ(memo.size(), after_full);
    }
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
