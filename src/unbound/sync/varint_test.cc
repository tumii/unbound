/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/varint.hpp"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>

#include "gtest/gtest.h"

// Unsigned LEB128 and zigzag varints: exact wire bytes, lengths at the group
// boundaries, round trips, and rejection of hostile input.
namespace unbound {
namespace {

constexpr std::uint64_t k_u64_max = std::numeric_limits<std::uint64_t>::max();
constexpr std::int64_t k_i64_max = std::numeric_limits<std::int64_t>::max();
constexpr std::int64_t k_i64_min = std::numeric_limits<std::int64_t>::min();

std::vector<std::byte> bytes(std::initializer_list<int> values) {
    std::vector<std::byte> out;
    for (int v : values) out.push_back(static_cast<std::byte>(v));
    return out;
}

std::vector<std::byte> encode(std::uint64_t v) {
    std::vector<std::byte> out;
    appendVarint(out, v);
    return out;
}

TEST(Varint, RoundTripAndLengthAtGroupBoundaries) {
    struct Case {
        std::uint64_t value;
        std::size_t length;
    };
    for (Case c : {Case{0, 1}, Case{127, 1}, Case{128, 2}, Case{16383, 2}, Case{16384, 3},
                   Case{(std::uint64_t{1} << 63) - 1, 9}, Case{std::uint64_t{1} << 63, 10},
                   Case{k_u64_max, 10}}) {
        std::vector<std::byte> out = encode(c.value);
        EXPECT_EQ(out.size(), c.length) << c.value;
        EXPECT_LE(out.size(), k_max_varint_bytes);
        std::size_t pos = 0;
        EXPECT_EQ(readVarint(out, pos), c.value);
        EXPECT_EQ(pos, out.size()) << c.value;
    }
}

TEST(Varint, ExactWireBytes) {
    EXPECT_EQ(encode(0), bytes({0x00}));
    EXPECT_EQ(encode(1), bytes({0x01}));
    EXPECT_EQ(encode(127), bytes({0x7F}));
    EXPECT_EQ(encode(128), bytes({0x80, 0x01}));
    EXPECT_EQ(encode(300), bytes({0xAC, 0x02}));
}

TEST(Varint, AppendKeepsExistingBytes) {
    std::vector<std::byte> out = bytes({0x55});
    appendVarint(out, 300);
    EXPECT_EQ(out, bytes({0x55, 0xAC, 0x02}));
}

TEST(Varint, BackToBackReadsAdvanceToTheNext) {
    std::vector<std::uint64_t> const values{300, 0, k_u64_max, 127, 16384};
    std::vector<std::byte> out;
    for (std::uint64_t v : values) appendVarint(out, v);
    std::size_t pos = 0;
    for (std::uint64_t v : values) {
        std::size_t const before = pos;
        EXPECT_EQ(readVarint(out, pos), v);
        EXPECT_EQ(pos - before, encode(v).size());
    }
    EXPECT_EQ(pos, out.size());
}

TEST(Varint, ReadsAtANonZeroStart) {
    std::vector<std::byte> const in = bytes({0xFF, 0xAC, 0x02});
    std::size_t pos = 1;
    EXPECT_EQ(readVarint(in, pos), 300u);
    EXPECT_EQ(pos, 3u);
}

TEST(Varint, EmptySpanThrows) {
    std::vector<std::byte> const in;
    std::size_t pos = 0;
    EXPECT_THROW((void)readVarint(in, pos), std::runtime_error);
}

TEST(Varint, TruncatedVarintThrows) {
    std::vector<std::byte> const in = bytes({0x80, 0x80});
    std::size_t pos = 0;
    EXPECT_THROW((void)readVarint(in, pos), std::runtime_error);
}

TEST(Varint, ElevenContinuationBytesThrow) {
    std::vector<std::byte> const in(11, std::byte{0x80});
    std::size_t pos = 0;
    EXPECT_THROW((void)readVarint(in, pos), std::runtime_error);
}

TEST(Varint, OverlongEvenWithTerminatorThrows) {
    std::vector<std::byte> in(10, std::byte{0x80});
    in.push_back(std::byte{0x00});
    std::size_t pos = 0;
    EXPECT_THROW((void)readVarint(in, pos), std::runtime_error);
}

TEST(Varint, TenthByteAboveLowestBitThrows) {
    std::vector<std::byte> in(9, std::byte{0x80});
    in.push_back(std::byte{0x02});
    std::size_t pos = 0;
    EXPECT_THROW((void)readVarint(in, pos), std::runtime_error);
}

TEST(Varint, TenthByteWithLowestBitIsAccepted) {
    std::vector<std::byte> in(9, std::byte{0x80});
    in.push_back(std::byte{0x01});
    std::size_t pos = 0;
    EXPECT_EQ(readVarint(in, pos), std::uint64_t{1} << 63);
    EXPECT_EQ(pos, 10u);
}

TEST(Varint, NonCanonicalPaddingIsAcceptedAsItsValue) {
    std::vector<std::byte> const in = bytes({0x80, 0x00});
    std::size_t pos = 0;
    EXPECT_EQ(readVarint(in, pos), 0u);
    EXPECT_EQ(pos, 2u);
}

TEST(Zigzag, SmallValuesInterleave) {
    static_assert(zigzag(0) == 0);
    EXPECT_EQ(zigzag(0), 0u);
    EXPECT_EQ(zigzag(-1), 1u);
    EXPECT_EQ(zigzag(1), 2u);
    EXPECT_EQ(zigzag(-2), 3u);
    EXPECT_EQ(zigzag(2), 4u);
}

TEST(Zigzag, ExtremesMapToTheTop) {
    EXPECT_EQ(zigzag(k_i64_max), k_u64_max - 1);
    EXPECT_EQ(zigzag(k_i64_min), k_u64_max);
}

std::vector<std::int64_t> signedSamples() {
    std::int64_t const p31 = std::int64_t{1} << 31;
    std::int64_t const p40 = std::int64_t{1} << 40;
    return {0, -1, 1, -2, 2, k_i64_max, k_i64_min, p31, -p31, p40, -p40, 63, 64, -64, -65};
}

TEST(Zigzag, UnzigzagInvertsZigzag) {
    for (std::int64_t v : signedSamples()) EXPECT_EQ(unzigzag(zigzag(v)), v) << v;
}

TEST(Zigzag, ZigzagInvertsUnzigzag) {
    for (std::uint64_t u : {std::uint64_t{0}, std::uint64_t{1}, k_u64_max}) {
        EXPECT_EQ(zigzag(unzigzag(u)), u) << u;
    }
}

TEST(ZigzagVarint, RoundTrip) {
    std::vector<std::byte> out;
    for (std::int64_t v : signedSamples()) appendZigzagVarint(out, v);
    std::size_t pos = 0;
    for (std::int64_t v : signedSamples()) EXPECT_EQ(readZigzagVarint(out, pos), v) << v;
    EXPECT_EQ(pos, out.size());
}

TEST(ZigzagVarint, EncodesAsVarintOfZigzag) {
    for (std::int64_t v : signedSamples()) {
        std::vector<std::byte> out;
        appendZigzagVarint(out, v);
        EXPECT_EQ(out, encode(zigzag(v))) << v;
    }
}

TEST(ZigzagVarint, OneByteBandIsMinus64To63) {
    auto length = [](std::int64_t v) {
        std::vector<std::byte> out;
        appendZigzagVarint(out, v);
        return out.size();
    };
    EXPECT_EQ(length(-64), 1u);
    EXPECT_EQ(length(63), 1u);
    EXPECT_EQ(length(-65), 2u);
    EXPECT_EQ(length(64), 2u);
}

TEST(ZigzagVarint, MalformedInputThrows) {
    std::vector<std::byte> const truncated = bytes({0x80});
    std::size_t pos = 0;
    EXPECT_THROW((void)readZigzagVarint(truncated, pos), std::runtime_error);
    std::vector<std::byte> const empty;
    pos = 0;
    EXPECT_THROW((void)readZigzagVarint(empty, pos), std::runtime_error);
}

}  // namespace
}  // namespace unbound
