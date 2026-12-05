/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/byte_delta.hpp"

#include <cstdint>
#include <stdexcept>

namespace unbound {

namespace {

// A mismatch region only ends once this many bytes match again -- shorter
// matches aren't worth an op header's 4 bytes.
constexpr std::size_t k_min_equal_run = 8;
constexpr std::size_t k_max_run = 0xFFFF;  // u16 op fields

void putU16(std::vector<std::byte>& out, std::size_t v) {
    out.push_back(static_cast<std::byte>(v & 0xFF));
    out.push_back(static_cast<std::byte>((v >> 8) & 0xFF));
}

void putU32(std::vector<std::byte>& out, std::size_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFF));
}

}  // namespace

std::vector<std::byte> encodeByteDelta(std::vector<std::byte> const& base,
                                       std::vector<std::byte> const& target) {
    std::vector<std::byte> out;
    putU32(out, target.size());
    std::size_t bp = 0;  // base cursor (advances in lockstep with the target)
    std::size_t tp = 0;  // target cursor
    while (tp < target.size()) {
        // Equal run at the aligned cursors.
        std::size_t eq = 0;
        while (bp + eq < base.size() && tp + eq < target.size() &&
               base[bp + eq] == target[tp + eq] && eq < k_max_run) {
            ++eq;
        }
        // Literal run: until an equal run worth an op header starts again.
        std::size_t lit = 0;
        while (tp + eq + lit < target.size() && lit < k_max_run) {
            std::size_t match = 0;
            while (match < k_min_equal_run && bp + eq + lit + match < base.size() &&
                   tp + eq + lit + match < target.size() &&
                   base[bp + eq + lit + match] == target[tp + eq + lit + match]) {
                ++match;
            }
            if (match >= k_min_equal_run) break;
            ++lit;
        }
        putU16(out, eq);
        putU16(out, lit);
        out.insert(out.end(), target.begin() + static_cast<std::ptrdiff_t>(tp + eq),
                   target.begin() + static_cast<std::ptrdiff_t>(tp + eq + lit));
        tp += eq + lit;
        bp += eq + lit;
        if (bp > base.size()) bp = base.size();
    }
    return out;
}

std::vector<std::byte> decodeByteDelta(std::vector<std::byte> const& base,
                                       std::vector<std::byte> const& delta) {
    std::size_t pos = 0;
    auto const u8 = [&]() -> std::uint32_t {
        if (pos >= delta.size()) throw std::runtime_error("byte delta: truncated");
        return std::to_integer<std::uint8_t>(delta[pos++]);
    };
    auto const u16 = [&]() { return u8() | (u8() << 8); };
    std::uint32_t target_len = 0;
    for (int i = 0; i < 4; ++i) target_len |= u8() << (8 * i);
    // Same conservative plausibility bound as the deserializers: a forged
    // length must not reserve gigabytes.
    if (target_len > base.size() + delta.size() * k_max_run)
        throw std::runtime_error("byte delta: implausible target length");

    std::vector<std::byte> out;
    out.reserve(target_len);
    std::size_t bp = 0;
    while (out.size() < target_len) {
        std::uint32_t const eq = u16();
        std::uint32_t const lit = u16();
        if (eq == 0 && lit == 0) throw std::runtime_error("byte delta: no progress");
        if (bp + eq > base.size()) throw std::runtime_error("byte delta: equal run past base");
        out.insert(out.end(), base.begin() + static_cast<std::ptrdiff_t>(bp),
                   base.begin() + static_cast<std::ptrdiff_t>(bp + eq));
        bp += eq;
        if (pos + lit > delta.size()) throw std::runtime_error("byte delta: truncated literals");
        out.insert(out.end(), delta.begin() + static_cast<std::ptrdiff_t>(pos),
                   delta.begin() + static_cast<std::ptrdiff_t>(pos + lit));
        pos += lit;
        bp += lit;  // aligned model: literals skip base bytes too
        if (bp > base.size()) bp = base.size();
    }
    if (out.size() != target_len) throw std::runtime_error("byte delta: length mismatch");
    return out;
}

}  // namespace unbound
