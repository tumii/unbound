/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/varint.hpp"

#include <stdexcept>

namespace unbound {

void appendVarint(std::vector<std::byte>& out, std::uint64_t v) {
    while (v >= 0x80) {
        out.push_back(static_cast<std::byte>((v & 0x7F) | 0x80));
        v >>= 7;
    }
    out.push_back(static_cast<std::byte>(v));
}

std::uint64_t readVarint(std::span<std::byte const> bytes, std::size_t& pos) {
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < k_max_varint_bytes; ++i) {
        if (pos >= bytes.size()) throw std::runtime_error("varint: truncated");
        auto const b = static_cast<std::uint8_t>(bytes[pos++]);
        if (i == k_max_varint_bytes - 1 && (b & 0x7F) > 1) {
            throw std::runtime_error("varint: overflow");
        }
        v |= std::uint64_t{b & 0x7Fu} << (7 * i);
        if ((b & 0x80) == 0) return v;
    }
    throw std::runtime_error("varint: longer than 10 bytes");
}

void appendZigzagVarint(std::vector<std::byte>& out, std::int64_t v) {
    appendVarint(out, zigzag(v));
}

std::int64_t readZigzagVarint(std::span<std::byte const> bytes, std::size_t& pos) {
    return unzigzag(readVarint(bytes, pos));
}

}  // namespace unbound
