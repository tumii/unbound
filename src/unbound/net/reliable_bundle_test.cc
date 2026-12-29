/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/reliable_bundle.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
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

TEST(ReliableBundleTest, TheMaskRoundTripsWithAndWithoutEntries) {
    for (std::uint32_t mask : {std::uint32_t{1}, std::uint32_t{1} << 31, k_u32_max}) {
        ReliableBundle const bare{.epoch = 2, .ack = 9, .entries = {}, .received_mask = mask};
        ReliableBundle const full{
            .epoch = 2, .ack = 9, .entries = {{4, false, bytesOf(3)}}, .received_mask = mask};
        EXPECT_EQ(roundTrip(bare), bare) << mask;
        EXPECT_EQ(roundTrip(full), full) << mask;
    }
}

// --- The ack unit ---

std::vector<std::byte> encoded(ReliableAck const& ack) {
    std::vector<std::byte> out;
    appendReliableAck(out, ack);
    return out;
}

ReliableAck readFrom(std::vector<std::byte> const& bytes) {
    std::size_t pos = 0;
    return readReliableAck(bytes, pos);
}

// Epoch 1, then `ack` and `mask` as varints.
std::vector<std::byte> rawUnit(std::uint64_t ack, std::uint64_t mask) {
    std::vector<std::byte> out{std::byte{1}, std::byte{0}, std::byte{0}, std::byte{0}};
    appendVarint(out, ack);
    appendVarint(out, mask);
    return out;
}

TEST(ReliableAckTest, AUnitInTheMiddleOfABufferRoundTripsWithinItsSizeBound) {
    for (std::uint32_t epoch : {std::uint32_t{0}, k_u32_max}) {
        for (std::uint64_t ack : {std::uint64_t{0}, k_u64_max}) {
            for (std::uint32_t mask :
                 {std::uint32_t{0}, std::uint32_t{1}, std::uint32_t{1} << 31, k_u32_max}) {
                SCOPED_TRACE(::testing::Message() << epoch << " " << ack << " " << mask);
                ReliableAck const unit{.epoch = epoch, .ack = ack, .received_mask = mask};
                std::vector<std::byte> buffer = bytesOf(3);
                appendReliableAck(buffer, unit);
                std::size_t const end = buffer.size();
                EXPECT_LE(end - 3, k_reliable_ack_max_bytes);
                buffer.push_back(std::byte{0x5A});
                std::size_t pos = 3;
                EXPECT_EQ(readReliableAck(buffer, pos), unit);
                EXPECT_EQ(pos, end);
            }
        }
    }
}

TEST(ReliableAckTest, AZeroMaskTakesOneByte) {
    std::vector<std::byte> without_mask{std::byte{1}, std::byte{0}, std::byte{0}, std::byte{0}};
    appendVarint(without_mask, 300);
    EXPECT_EQ(encoded({.epoch = 1, .ack = 300}).size(), without_mask.size() + 1);
}

TEST(ReliableAckTest, EveryTruncationIsRejected) {
    std::vector<std::byte> const whole =
        encoded({.epoch = 7, .ack = k_u64_max, .received_mask = k_u32_max});
    for (std::size_t n = 0; n < whole.size(); ++n) {
        std::size_t pos = 0;
        EXPECT_THROW((void)readReliableAck(std::span(whole).first(n), pos), std::runtime_error)
            << n << " bytes";
    }
}

TEST(ReliableAckTest, AMalformedVarintIsRejectedInEitherField) {
    std::vector<std::byte> const epoch(4, std::byte{0});
    std::vector<std::byte> eleven(10, std::byte{0x80});
    eleven.push_back(std::byte{0});

    std::vector<std::byte> bad_ack = epoch;
    bad_ack.insert(bad_ack.end(), eleven.begin(), eleven.end());
    appendVarint(bad_ack, 0);
    EXPECT_THROW((void)readFrom(bad_ack), std::runtime_error);

    std::vector<std::byte> bad_mask = epoch;
    appendVarint(bad_mask, 0);
    bad_mask.insert(bad_mask.end(), eleven.begin(), eleven.end());
    EXPECT_THROW((void)readFrom(bad_mask), std::runtime_error);
}

TEST(ReliableAckTest, AMaskAbove32BitsIsRejected) {
    EXPECT_EQ(readFrom(rawUnit(5, k_u32_max)).received_mask, k_u32_max);
    EXPECT_THROW((void)readFrom(rawUnit(5, std::uint64_t{k_u32_max} + 1)), std::runtime_error);
    EXPECT_THROW((void)readFrom(rawUnit(5, k_u64_max)), std::runtime_error);
}

// --- Size bounds ---

TEST(ReliableBundleTest, ALargestEntryWithLargestSeqAndAckStaysWithinTheDocumentedBound) {
    ReliableBundle const b{.epoch = k_u32_max,
                           .ack = k_u64_max,
                           .entries = {{k_u64_max, true, bytesOf(8191)}},
                           .received_mask = k_u32_max};
    std::vector<std::byte> const dg = encodeReliableBundle(b);
    EXPECT_LE(dg.size(), k_reliable_single_payload_overhead_bytes + 8191);
    EXPECT_EQ(decodeReliableBundle(dg), b);
}

TEST(ReliableBundleTest, AChunkSizedEntryFitsAWholeDatagram) {
    ReliableBundle const b{.epoch = k_u32_max,
                           .ack = k_u64_max,
                           .entries = {{k_u64_max, true, bytesOf(k_reliable_chunk_bytes)}},
                           .received_mask = k_u32_max};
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
    EXPECT_EQ(encodeReliableBundle(b), dg);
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

TEST(ReliableBundleTest, AMaskAbove32BitsIsRejected) {
    EXPECT_THROW((void)decodeReliableBundle(header(1, 0, 0, std::uint64_t{k_u32_max} + 1)),
                 std::runtime_error);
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

// A bundle with one empty entry whose `field`-th varint (ack, received_mask, count, seq_field,
// length) is `raw` instead of its canonical bytes.
std::vector<std::byte> withRawVarint(std::size_t field, std::vector<std::byte> const& raw) {
    std::vector<std::byte> out = encodeReliableBundle(ReliableBundle{.epoch = 1});
    out.resize(5);
    std::vector<std::uint64_t> const values{1, 1, 1, 1, 0};
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i == field) {
            out.insert(out.end(), raw.begin(), raw.end());
        } else {
            appendVarint(out, values[i]);
        }
    }
    return out;
}

// `value` (below 2^7) padded to `size` varint bytes, the last of them `last`.
std::vector<std::byte> paddedVarint(std::uint8_t value, std::size_t size, std::uint8_t last = 0) {
    std::vector<std::byte> out(size, std::byte{0x80});
    out.front() |= std::byte{value};
    out.back() = std::byte{last};
    return out;
}

TEST(ReliableBundleTest, EveryVarintFieldIsReadAsReadVarintDoes) {
    std::vector<std::uint8_t> const values{1, 1, 1, 1, 0};
    for (std::size_t field = 0; field < values.size(); ++field) {
        SCOPED_TRACE(field);
        ReliableBundle const expected{
            .epoch = 1, .ack = 1, .entries = {{1, false, {}}}, .received_mask = 1};
        EXPECT_EQ(decodeReliableBundle(
                      withRawVarint(field, paddedVarint(values[field], k_max_varint_bytes))),
                  expected);
        EXPECT_THROW((void)decodeReliableBundle(
                         withRawVarint(field, paddedVarint(values[field], k_max_varint_bytes + 1))),
                     std::runtime_error);
        EXPECT_THROW((void)decodeReliableBundle(
                         withRawVarint(field, paddedVarint(values[field], k_max_varint_bytes, 2))),
                     std::runtime_error);
    }
}

// What decoding `dg` throws; empty when it does not.
std::string decodeError(std::vector<std::byte> const& dg) {
    try {
        (void)decodeReliableBundle(dg);
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return {};
}

TEST(ReliableBundleTest, EveryRejectionButAMalformedVarintIsNamedANetMessageError) {
    std::vector<std::byte> other_type = header(1, 0, 0);
    other_type[0] = static_cast<std::byte>(MessageType::k_hello);
    std::vector<std::byte> four_bytes = header(1, 0, 0);
    four_bytes.resize(4);
    std::vector<std::byte> zero_seq = header(1, 0, 1);
    appendEntry(zero_seq, 0, 1);
    std::vector<std::byte> zero_delta = header(1, 0, 2);
    appendEntry(zero_delta, 4, 1);
    appendEntry(zero_delta, 0, 1);
    std::vector<std::byte> past_last_seq = header(1, 0, 2);
    appendEntry(past_last_seq, k_u64_max, 1);
    appendEntry(past_last_seq, 1, 1);
    std::vector<std::byte> long_entry = header(1, 0, 1);
    appendEntry(long_entry, 1, 4, false, 3);
    std::vector<std::byte> trailing = header(1, 0, 0);
    trailing.push_back(std::byte{0});

    struct Case {
        char const* name;
        std::vector<std::byte> datagram;
    };
    std::vector<Case> const cases{
        {"another type byte", other_type},
        {"four bytes", four_bytes},
        {"a mask above 32 bits", header(1, 0, 0, std::uint64_t{k_u32_max} + 1)},
        {"a first seq of 0", zero_seq},
        {"a seq delta of 0", zero_delta},
        {"a seq past the largest", past_last_seq},
        {"an entry past the end", long_entry},
        {"a trailing byte", trailing},
    };
    for (Case const& c : cases) {
        EXPECT_TRUE(decodeError(c.datagram).starts_with("net message: "))
            << c.name << ": '" << decodeError(c.datagram) << "'";
    }
}

// --- Epoch peek ---

TEST(ReliableBundleTest, TheEpochPeekEqualsTheDecodedEpoch) {
    for (std::uint32_t epoch : {std::uint32_t{0}, std::uint32_t{0x01020304U}, k_u32_max}) {
        std::vector<std::byte> const dg =
            encodeReliableBundle(ReliableBundle{.epoch = epoch,
                                                .ack = 4,
                                                .entries = {{2, false, bytesOf(3)}},
                                                .received_mask = k_u32_max});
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
