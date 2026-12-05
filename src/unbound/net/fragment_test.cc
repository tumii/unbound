/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/fragment.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <vector>

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

constexpr std::uint32_t k_id = 0xA1B2C3D4u;

// A payload of `size` bytes whose first byte is `first` (when non-empty) and the rest a pattern.
Bytes payloadOf(std::size_t size, std::byte first = std::byte{0x01}) {
    Bytes p(size);
    for (std::size_t i = 0; i < size; ++i) {
        p[i] = static_cast<std::byte>((i * 31 + 7) & 0xFF);
    }
    if (size > 0) {
        p[0] = first;
    }
    return p;
}

std::size_t ceilDiv(std::size_t a, std::size_t b) { return (a + b - 1) / b; }

// Every fragment's header: tag, LE id, index i, count n; every datagram within the whole bound;
// the concatenated chunks equal the payload.
void expectFragmentsOf(Bytes const& payload, std::vector<Bytes> const& dgs, std::uint32_t id) {
    std::size_t const n = dgs.size();
    ASSERT_EQ(n, ceilDiv(payload.size(), k_fragment_chunk_bytes));
    Bytes joined;
    for (std::size_t i = 0; i < n; ++i) {
        Bytes const& d = dgs[i];
        ASSERT_GT(d.size(), k_fragment_header_bytes) << "every chunk is non-empty";
        EXPECT_LE(d.size(), k_max_whole_payload_bytes);
        EXPECT_EQ(d[0], k_fragment_tag);
        std::uint32_t got_id = 0;
        for (std::size_t b = 0; b < 4; ++b) {
            got_id |= std::to_integer<std::uint32_t>(d[1 + b]) << (8 * b);
        }
        EXPECT_EQ(got_id, id);
        EXPECT_EQ(std::to_integer<std::size_t>(d[5]), i);
        EXPECT_EQ(std::to_integer<std::size_t>(d[6]), n);
        joined.insert(joined.end(), d.begin() + k_fragment_header_bytes, d.end());
    }
    EXPECT_EQ(joined, payload);
}

void expectWhole(Bytes const& payload, std::vector<Bytes> const& dgs) {
    ASSERT_EQ(dgs.size(), 1u);
    EXPECT_EQ(dgs[0], payload);
    EXPECT_LE(dgs[0].size(), k_max_whole_payload_bytes);
}

// --- fragmentPayload -----------------------------------------------------

TEST(FragmentPayloadTest, EmptyPayloadIsOneEmptyDatagram) {
    Bytes const p;
    expectWhole(p, fragmentPayload(p, k_id));
}

TEST(FragmentPayloadTest, OneNonTagByteIsWhole) {
    Bytes const p = payloadOf(1);
    expectWhole(p, fragmentPayload(p, k_id));
}

TEST(FragmentPayloadTest, ExactlyTheWholeBoundIsWhole) {
    Bytes const p = payloadOf(k_max_whole_payload_bytes);
    expectWhole(p, fragmentPayload(p, k_id));
}

TEST(FragmentPayloadTest, OneOverTheWholeBoundFragments) {
    Bytes const p = payloadOf(k_max_whole_payload_bytes + 1);
    std::vector<Bytes> const dgs = fragmentPayload(p, k_id);
    EXPECT_GE(dgs.size(), 2u);
    expectFragmentsOf(p, dgs, k_id);
}

TEST(FragmentPayloadTest, LoneTagByteTravelsAsOneFragment) {
    Bytes const p{k_fragment_tag};
    std::vector<Bytes> const dgs = fragmentPayload(p, k_id);
    ASSERT_EQ(dgs.size(), 1u);
    expectFragmentsOf(p, dgs, k_id);
}

TEST(FragmentPayloadTest, TagFirstPayloadAtTheWholeBoundFragments) {
    Bytes const p = payloadOf(k_max_whole_payload_bytes, k_fragment_tag);
    expectFragmentsOf(p, fragmentPayload(p, k_id), k_id);
}

TEST(FragmentPayloadTest, MaximumMessageUsesEveryFragment) {
    Bytes const p = payloadOf(k_max_message_bytes);
    std::vector<Bytes> const dgs = fragmentPayload(p, k_id);
    EXPECT_EQ(dgs.size(), k_max_fragments);
    expectFragmentsOf(p, dgs, k_id);
}

TEST(FragmentPayloadTest, OverTheMaximumMessageIsEmpty) {
    Bytes const p = payloadOf(k_max_message_bytes + 1);
    EXPECT_TRUE(fragmentPayload(p, k_id).empty());
}

// --- FragmentAssembler ---------------------------------------------------

// Every payload class the fragmenter accepts.
std::vector<Bytes> deliverableClasses() {
    return {payloadOf(0),
            payloadOf(1),
            payloadOf(k_max_whole_payload_bytes),
            payloadOf(k_max_whole_payload_bytes + 1),
            Bytes{k_fragment_tag},
            payloadOf(k_max_whole_payload_bytes, k_fragment_tag),
            payloadOf(k_max_message_bytes)};
}

// A raw fragment datagram with the given header fields and chunk length.
Bytes rawFragment(std::uint32_t id, std::size_t index, std::size_t count, std::size_t chunk) {
    Bytes d{k_fragment_tag};
    for (std::size_t b = 0; b < 4; ++b) {
        d.push_back(static_cast<std::byte>((id >> (8 * b)) & 0xFF));
    }
    d.push_back(static_cast<std::byte>(index));
    d.push_back(static_cast<std::byte>(count));
    d.insert(d.end(), chunk, std::byte{0x42});
    return d;
}

TEST(FragmentAssemblerTest, WholeDatagramsPassThroughUnchanged) {
    FragmentAssembler a;
    // Hold one partial so "unchanged" is observable.
    ASSERT_FALSE(a.accept(rawFragment(9, 0, 2, 3)).has_value());
    ASSERT_EQ(a.partialCount(), 1u);
    for (Bytes const& p : {payloadOf(0), payloadOf(1), payloadOf(k_max_whole_payload_bytes)}) {
        std::optional<Bytes> const got = a.accept(p);
        ASSERT_TRUE(got.has_value());
        EXPECT_EQ(*got, p);
        EXPECT_EQ(a.partialCount(), 1u);
    }
}

TEST(FragmentAssemblerTest, InOrderDeliveryCompletesOnTheLastFragment) {
    Bytes const p = payloadOf(3 * k_fragment_chunk_bytes + 5);
    std::vector<Bytes> const dgs = fragmentPayload(p, k_id);
    ASSERT_GE(dgs.size(), 3u);
    FragmentAssembler a;
    for (std::size_t i = 0; i + 1 < dgs.size(); ++i) {
        EXPECT_FALSE(a.accept(dgs[i]).has_value());
        EXPECT_EQ(a.partialCount(), 1u);
    }
    std::optional<Bytes> const got = a.accept(dgs.back());
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(*got, p);
    EXPECT_EQ(a.partialCount(), 0u);
}

TEST(FragmentAssemblerTest, ReversedAndShuffledDeliveryCompleteOnce) {
    Bytes const p = payloadOf(5 * k_fragment_chunk_bytes + 1);
    std::vector<Bytes> dgs = fragmentPayload(p, k_id);
    std::vector<std::vector<Bytes>> orders;
    orders.emplace_back(dgs.rbegin(), dgs.rend());
    std::mt19937 rng(12345);
    for (int k = 0; k < 4; ++k) {
        std::shuffle(dgs.begin(), dgs.end(), rng);
        orders.push_back(dgs);
    }
    for (std::vector<Bytes> const& order : orders) {
        FragmentAssembler a;
        int completions = 0;
        for (std::size_t i = 0; i < order.size(); ++i) {
            std::optional<Bytes> const got = a.accept(order[i]);
            if (got.has_value()) {
                ++completions;
                EXPECT_EQ(i + 1, order.size()) << "completes on the last fragment only";
                EXPECT_EQ(*got, p);
            }
        }
        EXPECT_EQ(completions, 1);
        EXPECT_EQ(a.partialCount(), 0u);
    }
}

TEST(FragmentAssemblerTest, RoundTripsEveryPayloadClass) {
    for (Bytes const& p : deliverableClasses()) {
        FragmentAssembler a;
        std::optional<Bytes> got;
        for (Bytes const& d : fragmentPayload(p, k_id)) {
            ASSERT_FALSE(got.has_value()) << "completed before the last datagram";
            got = a.accept(d);
        }
        ASSERT_TRUE(got.has_value()) << "size " << p.size();
        EXPECT_EQ(*got, p);
        EXPECT_EQ(a.partialCount(), 0u);
    }
}

TEST(FragmentAssemblerTest, DuplicateFragmentIsIgnored) {
    Bytes const p = payloadOf(2 * k_fragment_chunk_bytes + 1);
    std::vector<Bytes> const dgs = fragmentPayload(p, k_id);
    ASSERT_EQ(dgs.size(), 3u);
    FragmentAssembler a;
    ASSERT_FALSE(a.accept(dgs[0]).has_value());
    EXPECT_FALSE(a.accept(dgs[0]).has_value());
    EXPECT_EQ(a.partialCount(), 1u);
    // The duplicate changed nothing: the rest still completes the original payload.
    ASSERT_FALSE(a.accept(dgs[1]).has_value());
    std::optional<Bytes> const got = a.accept(dgs[2]);
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(*got, p);
}

TEST(FragmentAssemblerTest, MalformedFragmentsAreDroppedWithoutStateChange) {
    Bytes header_only = rawFragment(7, 0, 2, 0);
    ASSERT_EQ(header_only.size(), k_fragment_header_bytes);
    std::vector<Bytes> const malformed = {
        header_only,
        rawFragment(7, 0, 0, 4),
        rawFragment(7, 0, k_max_fragments + 1, 4),
        rawFragment(7, 2, 2, 4),
        rawFragment(7, 0, 2, k_fragment_chunk_bytes + 1),
    };
    FragmentAssembler a;
    ASSERT_FALSE(a.accept(rawFragment(1, 0, 2, 4)).has_value());
    ASSERT_EQ(a.partialCount(), 1u);
    for (Bytes const& d : malformed) {
        EXPECT_FALSE(a.accept(d).has_value());
        EXPECT_EQ(a.partialCount(), 1u);
    }
    // The held partial is untouched: its second fragment completes it.
    std::optional<Bytes> const got = a.accept(rawFragment(1, 1, 2, 4));
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(got->size(), 8u);
}

TEST(FragmentAssemblerTest, CountMismatchDiscardsTheHeldPartial) {
    FragmentAssembler a;
    ASSERT_FALSE(a.accept(rawFragment(3, 0, 3, 4)).has_value());
    ASSERT_FALSE(a.accept(rawFragment(4, 0, 2, 4)).has_value());
    ASSERT_EQ(a.partialCount(), 2u);
    EXPECT_FALSE(a.accept(rawFragment(3, 1, 2, 4)).has_value());
    EXPECT_EQ(a.partialCount(), 1u);
}

TEST(FragmentAssemblerTest, EvictionDropsTheOldestPartial) {
    std::vector<std::vector<Bytes>> messages;
    std::vector<Bytes> payloads;
    for (std::size_t m = 0; m <= k_max_partial_messages; ++m) {
        payloads.push_back(payloadOf(k_max_whole_payload_bytes + 1 + m));
        messages.push_back(fragmentPayload(payloads.back(), static_cast<std::uint32_t>(100 + m)));
        ASSERT_EQ(messages.back().size(), 2u);
    }
    FragmentAssembler a;
    for (std::vector<Bytes> const& m : messages) {
        ASSERT_FALSE(a.accept(m[0]).has_value());
        EXPECT_LE(a.partialCount(), k_max_partial_messages);
    }
    EXPECT_EQ(a.partialCount(), k_max_partial_messages);
    EXPECT_FALSE(a.accept(messages.front()[1]).has_value()) << "the oldest was evicted";
    std::optional<Bytes> const newest = a.accept(messages.back()[1]);
    ASSERT_TRUE(newest.has_value());
    EXPECT_EQ(*newest, payloads.back());
}

TEST(FragmentAssemblerTest, ClearDiscardsEveryPartial) {
    FragmentAssembler a;
    ASSERT_FALSE(a.accept(rawFragment(1, 0, 2, 4)).has_value());
    ASSERT_FALSE(a.accept(rawFragment(2, 0, 2, 4)).has_value());
    ASSERT_EQ(a.partialCount(), 2u);
    a.clear();
    EXPECT_EQ(a.partialCount(), 0u);
    // The cleared partial no longer completes.
    EXPECT_FALSE(a.accept(rawFragment(1, 1, 2, 4)).has_value());
}

}  // namespace
}  // namespace unbound
