/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/siphash.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "gtest/gtest.h"

namespace unbound {
namespace {

// The published vectors: entry n is the output for the message bytes 00, 01, ... of length n under
// the key bytes 00..0f.
constexpr std::array<std::uint64_t, 16> k_published{
    0x726fdb47dd0e0e31, 0x74f839c593dc67fd, 0x0d6c8009d9a94f5a, 0x85676696d7fb7e2d,
    0xcf2794e0277187b7, 0x18765564cd99a68d, 0xcbc9466e58fee3ce, 0xab0200f58b01d137,
    0x93f5f5799a932462, 0x9e0082df0ba9e4b0, 0x7a5dbbc594ddb9f3, 0xf4b32f46226bada7,
    0x751e8fbc860ee5fb, 0x14ea5627c0843d90, 0xf723ca908e7af2ee, 0xa129ca6149be45e5,
};
constexpr SipHashKey k_published_key{0x0706050403020100, 0x0f0e0d0c0b0a0908};

TEST(SipHash24Test, GivesThePublishedOutputsForEveryLengthUpToFifteen) {
    std::array<std::byte, k_published.size()> message{};
    for (std::size_t i = 0; i < message.size(); ++i) message[i] = static_cast<std::byte>(i);
    for (std::size_t n = 0; n < k_published.size(); ++n) {
        EXPECT_EQ(sipHash24(k_published_key, std::span(message).first(n)), k_published[n])
            << "length " << n;
    }
}

TEST(SipHash24Test, BothHalvesOfTheKeyCount) {
    constexpr std::array<std::byte, 6> k_message{};
    std::uint64_t const zero = sipHash24({}, k_message);
    EXPECT_NE(sipHash24({.k0 = 1}, k_message), zero);
    EXPECT_NE(sipHash24({.k1 = 1}, k_message), zero);
    EXPECT_NE(sipHash24({.k0 = 1}, k_message), sipHash24({.k1 = 1}, k_message));
}

}  // namespace
}  // namespace unbound
