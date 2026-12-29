/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.
/// \file siphash.hpp
/// \brief SipHash-2-4, a keyed hash whose outputs do not give away the key.

#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>

namespace unbound {

/// \brief The 128-bit key of sipHash24: the published key bytes 0..7 and 8..15, little-endian.
struct SipHashKey {
    std::uint64_t k0 = 0;
    std::uint64_t k1 = 0;
};

namespace detail {

/// \brief The four working words of SipHash.
struct SipHashState {
    std::uint64_t v0 = 0;
    std::uint64_t v1 = 0;
    std::uint64_t v2 = 0;
    std::uint64_t v3 = 0;

    /// \brief Applies `rounds` SipRounds.
    constexpr void mix(int rounds) {
        for (int i = 0; i < rounds; ++i) {
            v0 += v1;
            v1 = std::rotl(v1, 13) ^ v0;
            v0 = std::rotl(v0, 32);
            v2 += v3;
            v3 = std::rotl(v3, 16) ^ v2;
            v0 += v3;
            v3 = std::rotl(v3, 21) ^ v0;
            v2 += v1;
            v1 = std::rotl(v1, 17) ^ v2;
            v2 = std::rotl(v2, 32);
        }
    }

    /// \brief Takes in one 8-byte message word with the two compression rounds.
    constexpr void compress(std::uint64_t word) {
        v3 ^= word;
        mix(2);
        v0 ^= word;
    }
};

}  // namespace detail

/// \brief SipHash-2-4 (Aumasson and Bernstein) of `message` under `key`, 64-bit output. Pure.
/// \detail Any length, 0 included. The published vectors list the output's bytes least
///   significant first.
[[nodiscard]] constexpr std::uint64_t sipHash24(SipHashKey const& key,
                                                std::span<std::byte const> message) {
    detail::SipHashState state{key.k0 ^ 0x736f6d6570736575ULL, key.k1 ^ 0x646f72616e646f6dULL,
                               key.k0 ^ 0x6c7967656e657261ULL, key.k1 ^ 0x7465646279746573ULL};
    std::uint64_t word = 0;
    for (std::size_t i = 0; i < message.size(); ++i) {
        word |= std::to_integer<std::uint64_t>(message[i]) << (8 * (i % 8));
        if (i % 8 == 7) {
            state.compress(word);
            word = 0;
        }
    }
    state.compress(word | (static_cast<std::uint64_t>(message.size()) << 56));
    state.v2 ^= 0xff;
    state.mix(4);
    return state.v0 ^ state.v1 ^ state.v2 ^ state.v3;
}

}  // namespace unbound
