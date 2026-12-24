/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

// An integer binary range coder: a string of binary decisions with given probabilities and of raw
// bits, packed into whole bytes. The string marks its own end, so it needs no length beside it.
namespace unbound {

/// \brief The number of parts a probability is counted in: `p0` / k_range_probability_one.
inline constexpr std::uint32_t k_range_probability_one = 4096;
/// \brief log2 of k_range_probability_one, and the most raw bits one coder step takes.
inline constexpr unsigned k_range_probability_bits = 12;
/// \brief The coder shifts a byte out whenever its range falls below this.
inline constexpr std::uint32_t k_range_min = std::uint32_t{1} << 24;

/// \brief The last bytes of a coded string.
struct RangeTail {
    /// 1 to 4.
    unsigned bytes = 0;
    /// The top `bytes` bytes of a 32-bit number; bit 32 is a carry into the bytes before.
    std::uint64_t value = 0;
};

/// \brief The shortest tail that names a number inside [low, low + range) whatever bytes follow
///   it: the smallest n in 1..4 for which a multiple V of 2^(32 - 8n) with low <= V and
///   V + 2^(32 - 8n) <= low + range exists, and the smallest such V. Pure.
/// \pre range >= 1.
[[nodiscard]] constexpr RangeTail rangeTail(std::uint32_t low, std::uint32_t range) {
    std::uint64_t const end = std::uint64_t{low} + range;
    for (unsigned n = 1; n < 4; ++n) {
        std::uint64_t const step = std::uint64_t{1} << (32 - 8 * n);
        std::uint64_t const v = (std::uint64_t{low} + step - 1) & ~(step - 1);
        if (v + step <= end) return {.bytes = n, .value = v};
    }
    return {.bytes = 4, .value = low};
}

/// \brief Writes binary decisions and raw bits as one string of whole bytes.
class RangeEncoder {
   public:
    /// \brief Appends to `out`, which outlives this and is not touched by others until finish().
    explicit RangeEncoder(std::vector<std::byte>& out) : m_out(out) {}

    /// \brief Writes `value`; `p0` / 4096 is the assumed probability of false.
    /// \pre 1 <= p0 <= 4095.
    void bit(std::uint16_t p0, bool value) {
        std::uint32_t const bound = (m_range >> k_range_probability_bits) * p0;
        if (value) {
            m_low += bound;
            m_range -= bound;
        } else {
            m_range = bound;
        }
        shiftOut();
    }

    /// \brief Writes the low `count` bits of `value`, all equally likely. count == 0 writes
    /// nothing.
    /// \pre count <= 64; value < 2^count.
    void raw(unsigned count, std::uint64_t value) {
        while (count > 0) {
            unsigned const c = std::min(count, k_range_probability_bits);
            count -= c;
            std::uint64_t const chunk = (value >> count) & ((std::uint64_t{1} << c) - 1);
            m_range >>= c;
            m_low += chunk * m_range;
            shiftOut();
        }
    }

    /// \brief Ends the string: 1 to 4 more bytes, as few as possible.
    /// \detail The string decodes the same whatever bytes follow it. Call once, last.
    void finish() {
        RangeTail const tail = rangeTail(static_cast<std::uint32_t>(m_low), m_range);
        if ((tail.value >> 32) != 0) carry();
        for (unsigned i = 0; i < tail.bytes; ++i)
            m_out.push_back(static_cast<std::byte>((tail.value >> (24 - 8 * i)) & 0xFF));
    }

   private:
    /// \brief Adds one to the bytes already written, read as one big-endian number.
    /// \detail It never passes the string's first byte: the coded interval stays inside the start
    ///   interval [0, 2^32 - 1).
    void carry() {
        std::size_t i = m_out.size();
        while (m_out[--i] == std::byte{0xFF}) m_out[i] = std::byte{0};
        m_out[i] = static_cast<std::byte>(std::to_integer<unsigned>(m_out[i]) + 1);
    }

    /// \brief Hands a carry on and writes the top bytes of low until the range is k_range_min
    /// again.
    void shiftOut() {
        if ((m_low >> 32) != 0) {
            carry();
            m_low &= 0xFFFFFFFF;
        }
        while (m_range < k_range_min) {
            m_out.push_back(static_cast<std::byte>(m_low >> 24));
            m_low = (m_low << 8) & 0xFFFFFFFF;
            m_range <<= 8;
        }
    }

    std::vector<std::byte>& m_out;
    std::uint64_t m_low = 0;
    std::uint32_t m_range = 0xFFFFFFFF;
};

/// \brief Reads what RangeEncoder wrote, given the same sequence of calls.
/// \detail Past the end of its input it reads zeros; finish() tells whether that happened inside
///   the string.
class RangeDecoder {
   public:
    /// \brief Reads from the start of `bytes`, which outlive this and may go on after the string.
    explicit RangeDecoder(std::span<std::byte const> bytes) : m_bytes(bytes) {
        for (int i = 0; i < 4; ++i) m_code = (m_code << 8) | next();
    }

    /// \brief The next decision. On malformed input some value; never reads outside `bytes`.
    /// \pre 1 <= p0 <= 4095.
    [[nodiscard]] bool bit(std::uint16_t p0) {
        std::uint32_t const bound = (m_range >> k_range_probability_bits) * p0;
        bool const value = m_code >= bound;
        if (value) {
            m_code -= bound;
            m_low += bound;
            m_range -= bound;
        } else {
            m_range = bound;
        }
        shiftIn();
        return value;
    }

    /// \brief The next `count` raw bits.
    /// \pre count <= 64.
    /// \throws std::runtime_error on bits no encoder writes.
    [[nodiscard]] std::uint64_t raw(unsigned count) {
        std::uint64_t value = 0;
        while (count > 0) {
            unsigned const c = std::min(count, k_range_probability_bits);
            count -= c;
            m_range >>= c;
            std::uint32_t const chunk = m_code / m_range;
            if ((chunk >> c) != 0) throw std::runtime_error("range coder: raw bits out of range");
            m_code -= chunk * m_range;
            m_low += chunk * m_range;
            value = (value << c) | chunk;
            shiftIn();
        }
        return value;
    }

    /// \brief The length of the string that was read, after its last decision.
    /// \throws std::runtime_error when `bytes` is shorter than that.
    [[nodiscard]] std::size_t finish() const {
        std::size_t const length = m_shifts + rangeTail(m_low, m_range).bytes;
        if (length > m_bytes.size()) throw std::runtime_error("range coder: truncated");
        return length;
    }

   private:
    /// \brief The next input byte, or 0 past the end.
    std::uint32_t next() {
        if (m_pos >= m_bytes.size()) return 0;
        return std::to_integer<std::uint32_t>(m_bytes[m_pos++]);
    }

    /// \brief Takes one input byte per byte the encoder shifted out here.
    void shiftIn() {
        while (m_range < k_range_min) {
            m_code = (m_code << 8) | next();
            m_low <<= 8;
            m_range <<= 8;
            ++m_shifts;
        }
    }

    std::span<std::byte const> m_bytes;
    std::size_t m_pos = 0;
    std::size_t m_shifts = 0;
    std::uint32_t m_low = 0;
    std::uint32_t m_range = 0xFFFFFFFF;
    std::uint32_t m_code = 0;
};

}  // namespace unbound
