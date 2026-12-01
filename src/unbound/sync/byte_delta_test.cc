/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/byte_delta.hpp"

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "gtest/gtest.h"

// The snapshot channel's byte-level delta codec: exact reconstruction always,
// real compression for the typical case (long shared runs, scattered changes),
// hard rejection of malformed input.
namespace unbound {
namespace {

std::vector<std::byte> bytes(std::initializer_list<int> values) {
    std::vector<std::byte> out;
    for (int v : values) out.push_back(static_cast<std::byte>(v));
    return out;
}

// A deterministic pseudo-buffer of the given size.
std::vector<std::byte> patterned(std::size_t n, std::uint8_t seed) {
    std::vector<std::byte> out(n);
    std::uint8_t v = seed;
    for (std::size_t i = 0; i < n; ++i) {
        v = static_cast<std::uint8_t>(v * 31 + 7);
        out[i] = static_cast<std::byte>(v);
    }
    return out;
}

TEST(ByteDeltaTest, IdenticalBuffersCompressToNearNothing) {
    std::vector<std::byte> const base = patterned(2000, 1);
    std::vector<std::byte> const delta = encodeByteDelta(base, base);
    EXPECT_EQ(decodeByteDelta(base, delta), base);
    EXPECT_LT(delta.size(), 24u);  // header + a few op headers, no literals
}

TEST(ByteDeltaTest, ScatteredChangesRoundTripAndCompress) {
    std::vector<std::byte> const base = patterned(2000, 1);
    std::vector<std::byte> target = base;
    // Snapshot-like edits: a few positions/velocities change, the rest holds.
    for (std::size_t i : {17u, 18u, 19u, 500u, 501u, 1400u}) target[i] = std::byte{0xAB};
    std::vector<std::byte> const delta = encodeByteDelta(base, target);
    EXPECT_EQ(decodeByteDelta(base, delta), target);
    EXPECT_LT(delta.size(), target.size() / 4) << "no real compression on a sparse change";
}

TEST(ByteDeltaTest, DisjointAndResizedBuffersStillRoundTrip) {
    std::vector<std::byte> const base = patterned(300, 1);
    std::vector<std::byte> const longer = patterned(700, 99);   // nothing in common, longer
    std::vector<std::byte> const shorter = patterned(50, 123);  // shorter than base
    EXPECT_EQ(decodeByteDelta(base, encodeByteDelta(base, longer)), longer);
    EXPECT_EQ(decodeByteDelta(base, encodeByteDelta(base, shorter)), shorter);
    // Degenerate ends of the spectrum.
    std::vector<std::byte> const empty;
    EXPECT_EQ(decodeByteDelta(empty, encodeByteDelta(empty, base)), base);
    EXPECT_EQ(decodeByteDelta(base, encodeByteDelta(base, empty)), empty);
}

TEST(ByteDeltaTest, RunsLongerThanAnOpFieldRoundTrip) {
    // > 0xFFFF forces multiple equal-run ops.
    std::vector<std::byte> const base = patterned(200'000, 5);
    std::vector<std::byte> target = base;
    target[150'000] = std::byte{0x00};
    std::vector<std::byte> const delta = encodeByteDelta(base, target);
    EXPECT_EQ(decodeByteDelta(base, delta), target);
}

TEST(ByteDeltaTest, MalformedDeltasThrowInsteadOfMisbehaving) {
    std::vector<std::byte> const base = patterned(100, 1);
    std::vector<std::byte> const target = patterned(100, 2);
    std::vector<std::byte> delta = encodeByteDelta(base, target);

    std::vector<std::byte> truncated(delta.begin(), delta.begin() + 6);
    EXPECT_THROW(decodeByteDelta(base, truncated), std::runtime_error);

    // Header claims far more output than the ops can produce.
    std::vector<std::byte> forged = delta;
    forged[0] = std::byte{0xFF};
    forged[1] = std::byte{0xFF};
    forged[2] = std::byte{0xFF};
    forged[3] = std::byte{0x7F};
    EXPECT_THROW(decodeByteDelta(base, forged), std::runtime_error);

    // An equal-run op reaching past the base must be rejected.
    // Layout: u32 len, then u16 eq / u16 lit -- claim eq = 0xFFFF on a tiny base.
    std::vector<std::byte> const past_base = bytes({16, 0, 0, 0, /*eq*/ 0xFF, 0xFF, /*lit*/ 0, 0});
    EXPECT_THROW(decodeByteDelta(bytes({1, 2, 3}), past_base), std::runtime_error);

    // Zero-progress op stream must not loop forever.
    std::vector<std::byte> const no_progress = bytes({8, 0, 0, 0, 0, 0, 0, 0});
    EXPECT_THROW(decodeByteDelta(base, no_progress), std::runtime_error);
}

}  // namespace
}  // namespace unbound
