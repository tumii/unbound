/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/reliable_bundle.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/varint.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_u64_max = std::numeric_limits<std::uint64_t>::max();
constexpr std::uint32_t k_u32_max = std::numeric_limits<std::uint32_t>::max();

std::vector<std::byte> bytesOf(std::size_t n, std::uint8_t fill = 0x5A) {
    return std::vector<std::byte>(n, std::byte{fill});
}

ReliableBundle roundTrip(ReliableBundle const& b) {
    return decodeReliableBundle(encodeReliableBundle(b));
}

// The documented header: type byte, u32 epoch little-endian, varint ack, varint
// received_mask, varint count.
std::vector<std::byte> header(std::uint32_t epoch, std::uint64_t ack, std::uint64_t count,
                              std::uint64_t received_mask = 0) {
    std::vector<std::byte> out{static_cast<std::byte>(MessageType::k_reliable)};
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::byte>((epoch >> (8 * i)) & 0xFF));
    appendVarint(out, ack);
    appendVarint(out, received_mask);
    appendVarint(out, count);
    return out;
}

// One documented entry: varint seq_field, varint (len << 1 | more), len bytes.
void appendEntry(std::vector<std::byte>& out, std::uint64_t seq_field, std::size_t len,
                 bool more = false, std::size_t written = static_cast<std::size_t>(-1)) {
    appendVarint(out, seq_field);
    appendVarint(out, (static_cast<std::uint64_t>(len) << 1) | (more ? 1U : 0U));
    std::size_t const n = written == static_cast<std::size_t>(-1) ? len : written;
    for (std::size_t i = 0; i < n; ++i) out.push_back(std::byte{0x11});
}

// --- Round trips ---

TEST(ReliableBundleTest, ABundleWithNoEntriesRoundTrips) {
    ReliableBundle const b{.epoch = 7, .ack = 3, .entries = {}};
    EXPECT_EQ(roundTrip(b), b);
}

TEST(ReliableBundleTest, OneEntryAtSeqOneAndAtTheLargestSeqRoundTrip) {
    ReliableBundle const low{.epoch = 1, .ack = 0, .entries = {{1, false, bytesOf(3)}}};
    ReliableBundle const high{.epoch = 1, .ack = 0, .entries = {{k_u64_max, false, bytesOf(3)}}};
    EXPECT_EQ(roundTrip(low), low);
    EXPECT_EQ(roundTrip(high), high);
}

TEST(ReliableBundleTest, SeveralEntriesWithSmallAndLargeGapsRoundTrip) {
    ReliableBundle const b{.epoch = 2,
                           .ack = 9,
                           .entries = {{1, false, bytesOf(2)},
                                       {2, true, bytesOf(4)},
                                       {1'000'000'000'000ULL, false, bytesOf(1)},
                                       {k_u64_max, true, bytesOf(5)}}};
    EXPECT_EQ(roundTrip(b), b);
}

TEST(ReliableBundleTest, TheMoreFlagSurvivesOnEveryEntry) {
    ReliableBundle const b{
        .epoch = 0,
        .ack = 0,
        .entries = {{1, true, bytesOf(2)}, {2, false, bytesOf(2)}, {3, true, bytesOf(2)}}};
    EXPECT_EQ(roundTrip(b), b);
}

TEST(ReliableBundleTest, AnEntryWithNoBytesRoundTrips) {
    ReliableBundle const b{.epoch = 0, .ack = 0, .entries = {{4, false, {}}, {5, true, {}}}};
    EXPECT_EQ(roundTrip(b), b);
}

TEST(ReliableBundleTest, TheExtremeAcksAndEpochsRoundTrip) {
    for (std::uint32_t epoch : {std::uint32_t{0}, k_u32_max}) {
        for (std::uint64_t ack : {std::uint64_t{0}, k_u64_max}) {
            ReliableBundle const b{.epoch = epoch, .ack = ack, .entries = {{1, false, bytesOf(1)}}};
            EXPECT_EQ(roundTrip(b), b) << epoch << " " << ack;
        }
    }
}

TEST(ReliableBundleTest, TheDatagramIsTypedReliable) {
    EXPECT_EQ(messageType(encodeReliableBundle(ReliableBundle{})), MessageType::k_reliable);
}

// --- Size bounds ---

TEST(ReliableBundleTest, ALargestEntryWithLargestSeqAndAckStaysWithinTheDocumentedBound) {
    ReliableBundle const b{
        .epoch = k_u32_max, .ack = k_u64_max, .entries = {{k_u64_max, true, bytesOf(8191)}}};
    std::vector<std::byte> const dg = encodeReliableBundle(b);
    EXPECT_LE(dg.size(), k_reliable_single_payload_overhead_bytes + 8191);
    EXPECT_EQ(decodeReliableBundle(dg), b);
}

TEST(ReliableBundleTest, AChunkSizedEntryFitsAWholeDatagram) {
    ReliableBundle const b{.epoch = k_u32_max,
                           .ack = k_u64_max,
                           .entries = {{k_u64_max, true, bytesOf(k_reliable_chunk_bytes)}}};
    EXPECT_LE(encodeReliableBundle(b).size(), k_max_whole_payload_bytes);
}

TEST(ReliableBundleTest, TheOverheadsComposeAsDocumented) {
    EXPECT_EQ(k_reliable_single_payload_overhead_bytes,
              k_reliable_bundle_header_max_bytes + k_reliable_entry_overhead_max_bytes);
    EXPECT_EQ(k_reliable_chunk_bytes + k_reliable_single_payload_overhead_bytes,
              k_max_whole_payload_bytes);
}

TEST(ReliableBundleTest, AManyEntryBundleStaysWithinTheSummedBound) {
    ReliableBundle b{.epoch = 5, .ack = k_u64_max, .entries = {}};
    std::size_t bound = k_reliable_bundle_header_max_bytes;
    for (std::uint64_t s = 1; s <= 200; ++s) {
        b.entries.push_back({s * 1'000'000'007ULL, s % 2 == 0, bytesOf(s)});
        bound += k_reliable_entry_overhead_max_bytes + s;
    }
    std::vector<std::byte> const dg = encodeReliableBundle(b);
    EXPECT_LE(dg.size(), bound);
    EXPECT_EQ(decodeReliableBundle(dg), b);
}

// --- The documented wire layout ---

TEST(ReliableBundleTest, AHandWrittenDatagramInTheDocumentedLayoutDecodes) {
    std::vector<std::byte> dg = header(0x01020304U, 300, 2, 0x80000005U);
    appendEntry(dg, 5, 2, true);
    appendEntry(dg, 3, 0, false);
    ReliableBundle const b = decodeReliableBundle(dg);
    EXPECT_EQ(b.epoch, 0x01020304U);
    EXPECT_EQ(b.ack, 300U);
    EXPECT_EQ(b.received_mask, 0x80000005U);
    ASSERT_EQ(b.entries.size(), 2U);
    EXPECT_EQ(b.entries[0].seq, 5U);
    EXPECT_TRUE(b.entries[0].more);
    EXPECT_EQ(b.entries[0].bytes.size(), 2U);
    EXPECT_EQ(b.entries[1].seq, 8U);
    EXPECT_FALSE(b.entries[1].more);
    EXPECT_TRUE(b.entries[1].bytes.empty());
}

// --- Rejections ---

TEST(ReliableBundleTest, AnotherTypeByteIsRejected) {
    std::vector<std::byte> dg = encodeReliableBundle(ReliableBundle{.epoch = 1});
    dg[0] = static_cast<std::byte>(MessageType::k_hello);
    EXPECT_THROW((void)decodeReliableBundle(dg), std::runtime_error);
}

TEST(ReliableBundleTest, FourBytesAreRejected) {
    std::vector<std::byte> dg = header(1, 0, 0);
    dg.resize(4);
    EXPECT_THROW((void)decodeReliableBundle(dg), std::runtime_error);
}

TEST(ReliableBundleTest, ATruncatedAckVarintIsRejected) {
    std::vector<std::byte> dg = header(1, k_u64_max, 0);
    dg.resize(5 + 3);
    EXPECT_THROW((void)decodeReliableBundle(dg), std::runtime_error);
}

TEST(ReliableBundleTest, ATruncatedCountVarintIsRejected) {
    std::vector<std::byte> dg = header(1, 0, 300);
    dg.pop_back();
    EXPECT_THROW((void)decodeReliableBundle(dg), std::runtime_error);
}

TEST(ReliableBundleTest, AnElevenByteVarintIsRejected) {
    std::vector<std::byte> dg = header(1, 0, 0);
    dg.resize(5);
    for (int i = 0; i < 10; ++i) dg.push_back(std::byte{0x80});
    dg.push_back(std::byte{0x00});
    appendVarint(dg, 0);
    EXPECT_THROW((void)decodeReliableBundle(dg), std::runtime_error);
}

TEST(ReliableBundleTest, AFirstSeqOfZeroIsRejected) {
    std::vector<std::byte> dg = header(1, 0, 1);
    appendEntry(dg, 0, 1);
    EXPECT_THROW((void)decodeReliableBundle(dg), std::runtime_error);
}

TEST(ReliableBundleTest, ASeqDeltaOfZeroIsRejected) {
    std::vector<std::byte> dg = header(1, 0, 2);
    appendEntry(dg, 4, 1);
    appendEntry(dg, 0, 1);
    EXPECT_THROW((void)decodeReliableBundle(dg), std::runtime_error);
}

TEST(ReliableBundleTest, ADeltaPastTheLargestSeqIsRejected) {
    std::vector<std::byte> dg = header(1, 0, 2);
    appendEntry(dg, k_u64_max - 1, 1);
    appendEntry(dg, 2, 1);
    EXPECT_THROW((void)decodeReliableBundle(dg), std::runtime_error);
}

TEST(ReliableBundleTest, AnEntryLengthOneBytePastTheEndIsRejected) {
    std::vector<std::byte> dg = header(1, 0, 1);
    appendEntry(dg, 1, 4, false, 3);
    EXPECT_THROW((void)decodeReliableBundle(dg), std::runtime_error);
}

TEST(ReliableBundleTest, OneTrailingByteIsRejected) {
    std::vector<std::byte> dg =
        encodeReliableBundle(ReliableBundle{.epoch = 1, .ack = 2, .entries = {{1, false, {}}}});
    dg.push_back(std::byte{0});
    EXPECT_THROW((void)decodeReliableBundle(dg), std::runtime_error);
}

// --- Epoch peek ---

TEST(ReliableBundleTest, TheEpochPeekEqualsTheDecodedEpoch) {
    for (std::uint32_t epoch : {std::uint32_t{0}, std::uint32_t{0x01020304U}, k_u32_max}) {
        std::vector<std::byte> const dg = encodeReliableBundle(
            ReliableBundle{.epoch = epoch, .ack = 4, .entries = {{2, false, bytesOf(3)}}});
        EXPECT_EQ(decodeReliableBundleEpoch(dg), decodeReliableBundle(dg).epoch);
        EXPECT_EQ(decodeReliableBundleEpoch(dg), epoch);
    }
}

TEST(ReliableBundleTest, TheEpochPeekRejectsFourBytesAndAnotherType) {
    std::vector<std::byte> short_dg = header(1, 0, 0);
    short_dg.resize(4);
    EXPECT_THROW((void)decodeReliableBundleEpoch(short_dg), std::runtime_error);
    std::vector<std::byte> other = header(1, 0, 0);
    other[0] = static_cast<std::byte>(MessageType::k_hello);
    EXPECT_THROW((void)decodeReliableBundleEpoch(other), std::runtime_error);
}

}  // namespace
}  // namespace unbound
