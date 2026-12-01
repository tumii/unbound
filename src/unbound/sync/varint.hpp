/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace unbound {

/// \brief The most bytes one varint takes (a full 64-bit value).
inline constexpr std::size_t k_max_varint_bytes = 10;

/// \brief Appends `v` as an unsigned LEB128 varint: 7 bits per byte, least significant group
///   first, the high bit set on every byte but the last. 1 byte for v < 2^7, 2 for v < 2^14, ...,
///   10 for v >= 2^63.
void appendVarint(std::vector<std::byte>& out, std::uint64_t v);

/// \brief Reads one unsigned LEB128 varint starting at `bytes[pos]` and advances `pos` past it.
/// \throws std::runtime_error when the varint runs past the end of `bytes`, has more than
///   k_max_varint_bytes bytes, or its tenth byte carries more than its lowest bit (a value above
///   UINT64_MAX). `pos` is unspecified after a throw.
/// \detail Non-canonical encodings that stay within 10 bytes (a value padded with 0x80 bytes) are
///   accepted and read as their value.
[[nodiscard]] std::uint64_t readVarint(std::span<std::byte const> bytes, std::size_t& pos);

/// \brief The zigzag mapping of a signed value to an unsigned one: 0, -1, 1, -2, 2, ... map to
///   0, 1, 2, 3, 4, ...; INT64_MIN maps to UINT64_MAX. Pure; a bijection.
[[nodiscard]] constexpr std::uint64_t zigzag(std::int64_t v) {
    return (static_cast<std::uint64_t>(v) << 1) ^ static_cast<std::uint64_t>(v >> 63);
}

/// \brief The inverse of zigzag over all of std::uint64_t. Pure.
[[nodiscard]] constexpr std::int64_t unzigzag(std::uint64_t u) {
    return static_cast<std::int64_t>((u >> 1) ^ (~(u & 1) + 1));
}

/// \brief appendVarint(out, zigzag(v)).
void appendZigzagVarint(std::vector<std::byte>& out, std::int64_t v);

/// \brief unzigzag(readVarint(bytes, pos)).
/// \throws std::runtime_error as readVarint.
[[nodiscard]] std::int64_t readZigzagVarint(std::span<std::byte const> bytes, std::size_t& pos);

}  // namespace unbound
