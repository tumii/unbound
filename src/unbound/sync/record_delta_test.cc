#include "src/unbound/sync/record_delta.hpp"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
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
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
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

}  // namespace
}  // namespace unbound
