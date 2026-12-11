/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>

namespace unbound {

/// \brief A token bucket over caller-supplied time: at most `capacity` takes at once, then one
///   more per `refill_ns`.
/// \detail Starts full. A token is earned for every whole `refill_ns` that passes while the bucket
///   holds fewer than `capacity`, counted from the take that first left it below capacity;
///   time spent full earns nothing, and earned tokens never exceed `capacity`. Example with
///   capacity 3 and refill 1 s: three takes at t = 0 succeed, a fourth at 0 or 0.999 s fails,
///   one at 1 s succeeds, another at 1 s fails, one at 2 s succeeds; after 10 s idle three
///   takes succeed again and the fourth fails.
class TokenBucket {
   public:
    /// \brief A full bucket of `capacity` tokens earning one per `refill_ns`.
    /// \pre `capacity >= 1` and `refill_ns >= 1`; otherwise behaviour is unspecified.
    constexpr TokenBucket(int capacity, std::int64_t refill_ns)
        : m_capacity(capacity), m_refill_ns(refill_ns), m_tokens(capacity) {}

    /// \brief Takes one token at `now_ns` when one is available; returns whether it did.
    /// \pre `now_ns` is at least the value of every earlier call. An earlier value earns
    ///   nothing (it is treated as no time passed) and is otherwise judged like any call.
    [[nodiscard]] constexpr bool take(std::int64_t now_ns) {
        std::int64_t const now = m_last_ns ? std::max(now_ns, *m_last_ns) : now_ns;
        m_last_ns = now;
        if (m_tokens < m_capacity) {
            std::int64_t const earned = (now - m_refill_from_ns) / m_refill_ns;
            if (earned >= m_capacity - m_tokens) {
                m_tokens = m_capacity;
            } else {
                m_tokens += static_cast<int>(earned);
                m_refill_from_ns += earned * m_refill_ns;
            }
        }
        if (m_tokens == 0) return false;
        if (m_tokens == m_capacity) m_refill_from_ns = now;
        --m_tokens;
        return true;
    }

   private:
    int m_capacity;
    std::int64_t m_refill_ns;
    int m_tokens;
    std::int64_t m_refill_from_ns = 0;
    std::optional<std::int64_t> m_last_ns;
};

}  // namespace unbound
