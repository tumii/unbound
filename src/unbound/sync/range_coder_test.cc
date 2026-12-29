/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/range_coder.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <span>
#include <stdexcept>
#include <vector>

#include "gtest/gtest.h"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

/// One call on a coder: a decision with `p0`, or with `p0` 0 `count` raw bits.
struct Op {
    std::uint16_t p0 = 0;
    unsigned count = 0;
    std::uint64_t value = 0;
};

Op decision(std::uint16_t p0, bool value) { return {.p0 = p0, .count = 0, .value = value}; }
Op rawBits(unsigned count, std::uint64_t value) {
    return {.p0 = 0, .count = count, .value = value};
}

/// `before` with the string of `ops` appended.
Bytes encode(std::span<Op const> ops, Bytes before = {}) {
    RangeEncoder coder(before);
    for (Op const& op : ops) {
        if (op.p0 != 0) {
            coder.bit(op.p0, op.value != 0);
        } else {
            coder.raw(op.count, op.value);
        }
    }
    coder.finish();
    return before;
}

/// What a decoder makes of `ops`' calls: the values and, last, the string's length.
std::vector<std::uint64_t> decode(std::span<Op const> ops, std::span<std::byte const> bytes) {
    RangeDecoder coder(bytes);
    std::vector<std::uint64_t> read;
    for (Op const& op : ops) {
        if (op.p0 != 0) {
            read.push_back(coder.bit(op.p0) ? 1 : 0);
        } else {
            read.push_back(coder.raw(op.count));
        }
    }
    read.push_back(coder.finish());
    return read;
}

/// A pseudo-random mix of decisions at both ends and the middle of the probabilities and of raw
/// reads at and around the coder's step.
std::vector<Op> randomOps(std::uint64_t seed, std::size_t n) {
    constexpr std::array<std::uint16_t, 3> k_p0 = {1, 2048, 4095};
    constexpr std::array<unsigned, 6> k_counts = {0, 1, 12, 13, 63, 64};
    std::mt19937_64 rng(seed);
    std::vector<Op> ops;
    for (std::size_t i = 0; i < n; ++i) {
        if (rng() % 3 != 0) {
            std::uint16_t const p0 = k_p0.at(rng() % k_p0.size());
            ops.push_back(decision(p0, rng() % 2 != 0));
        } else {
            unsigned const count = k_counts.at(rng() % k_counts.size());
            ops.push_back(rawBits(count, count == 0 ? 0 : rng() >> (64 - count)));
        }
    }
    return ops;
}

void expectRoundTripWhateverFollows(std::span<Op const> ops) {
    Bytes const string = encode(ops);
    std::vector<std::uint64_t> want;
    for (Op const& op : ops) want.push_back(op.value);
    want.push_back(string.size());
    EXPECT_EQ(decode(ops, string), want);
    for (std::byte const after : {std::byte{0}, std::byte{0xFF}}) {
        Bytes longer = string;
        longer.insert(longer.end(), 16, after);
        EXPECT_EQ(decode(ops, longer), want) << std::to_integer<int>(after);
    }
}

TEST(RangeCoderTest, LongMixedSequencesRoundTripWhateverFollowsTheString) {
    for (std::uint64_t seed = 0; seed < 20; ++seed) {
        SCOPED_TRACE(seed);
        expectRoundTripWhateverFollows(randomOps(seed, 5000));
    }
}

TEST(RangeCoderTest, ShortSequencesRoundTripWhateverFollowsTheString) {
    for (std::uint64_t seed = 0; seed < 2000; ++seed) {
        SCOPED_TRACE(seed);
        expectRoundTripWhateverFollows(randomOps(seed, seed % 8));
    }
}

TEST(RangeCoderTest, SequencesThatForceCarriesRoundTrip) {
    for (std::size_t const n : {std::size_t{1}, std::size_t{100}, std::size_t{20'000}}) {
        SCOPED_TRACE(n);
        expectRoundTripWhateverFollows(std::vector<Op>(n, decision(1, true)));
        expectRoundTripWhateverFollows(std::vector<Op>(n, decision(4095, true)));
        expectRoundTripWhateverFollows(std::vector<Op>(n, rawBits(64, ~std::uint64_t{0})));
        std::vector<Op> mixed;
        for (std::size_t i = 0; i < n; ++i) {
            mixed.push_back(decision(1, true));
            mixed.push_back(rawBits(13, (1U << 13) - 1));
        }
        expectRoundTripWhateverFollows(mixed);
    }
}

TEST(RangeCoderTest, TheEncoderAppendsAndLeavesTheBytesBeforeAlone) {
    Bytes const before(3, std::byte{0xFF});
    for (std::uint64_t seed = 0; seed < 200; ++seed) {
        std::vector<Op> const ops = randomOps(seed, 40);
        Bytes const string = encode(ops);
        Bytes want = before;
        want.insert(want.end(), string.begin(), string.end());
        EXPECT_EQ(encode(ops, before), want) << seed;
    }
}

TEST(RangeCoderTest, AnEmptyInputDecidesSomethingAndFinishThrows) {
    RangeDecoder coder(std::span<std::byte const>{});
    EXPECT_THROW(static_cast<void>(coder.finish()), std::runtime_error);
    for (int i = 0; i < 100; ++i) static_cast<void>(coder.bit(2048));
    EXPECT_THROW(static_cast<void>(coder.finish()), std::runtime_error);
}

TEST(RangeCoderTest, AProperPrefixThrowsOrIsAStringOfAtMostItsLength) {
    for (std::uint64_t seed = 0; seed < 20; ++seed) {
        std::vector<Op> const ops = randomOps(seed, 60);
        Bytes const string = encode(ops);
        for (std::size_t length = 0; length < string.size(); ++length) {
            std::span<std::byte const> const prefix = std::span(string).first(length);
            try {
                EXPECT_LE(decode(ops, prefix).back(), length) << seed;
            } catch (std::runtime_error const&) {
                continue;
            }
        }
    }
}

TEST(RangeTailTest, TheTailNamesANumberInsideTheIntervalWhateverFollows) {
    std::mt19937_64 rng(1);
    for (int i = 0; i < 20'000; ++i) {
        auto const low = static_cast<std::uint32_t>(rng());
        std::uint32_t const range = (static_cast<std::uint32_t>(rng()) >> (rng() % 32)) | 1U;
        RangeTail const tail = rangeTail(low, range);
        ASSERT_GE(tail.bytes, 1U);
        ASSERT_LE(tail.bytes, 4U);
        std::uint64_t const step = std::uint64_t{1} << (32 - 8 * tail.bytes);
        EXPECT_EQ(tail.value % step, 0U);
        EXPECT_GE(tail.value, low);
        EXPECT_LE(tail.value + step, std::uint64_t{low} + range);
    }
}

}  // namespace
}  // namespace unbound
