/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

namespace unbound {

/// \brief Artificial link conditions for one direction of a stress client's link.
struct LinkConditions {
    int ping_ms = 0;        ///< round-trip delay added in total; each direction adds ping_ms / 2
    int jitter_ms = 0;      ///< each message adds a uniform extra delay in [0, jitter_ms] ms
    double loss_pct = 0.0;  ///< per wire datagram, in percent
};

/// \brief The probability that a message of `datagrams` wire datagrams is lost when each datagram
///   is lost independently with probability loss_pct / 100: 1 - (1 - loss_pct / 100)^datagrams.
/// \pre 0 <= loss_pct <= 100.
/// \detail 0 for datagrams == 0 or loss_pct == 0; 1 for loss_pct == 100 and datagrams >= 1. Pure.
[[nodiscard]] double messageLossProbability(double loss_pct, std::size_t datagrams);

/// \brief Delays and drops whole messages as LinkConditions describe, for one direction.
/// \detail Not thread-safe; one per direction per client.
class LinkConditioner {
   public:
    using Clock = std::chrono::steady_clock;

    /// \brief A conditioner whose drops and delays are drawn from `seed`.
    /// \pre conditions.ping_ms >= 0, conditions.jitter_ms >= 0, 0 <= conditions.loss_pct <= 100.
    LinkConditioner(LinkConditions conditions, std::uint32_t seed);

    /// \brief Offers one message at `now`. It is dropped with probability
    ///   messageLossProbability(loss_pct, fragmentPayload(message, 0).size()); otherwise it is
    ///   held until now + ping_ms / 2 (integer ms) + a uniform whole number of ms in
    ///   [0, jitter_ms].
    /// \detail With loss_pct == 0 nothing is dropped; with loss_pct == 100 every message is. The
    ///   same seed and the same calls give the same drops and delays.
    void push(Clock::time_point now, std::vector<std::byte> message);

    /// \brief Removes and returns every held message whose release time is at or before `now`,
    ///   ordered by release time, ties in push order. With all conditions 0, a message pushed at
    ///   t is released by release(t).
    [[nodiscard]] std::vector<std::vector<std::byte>> release(Clock::time_point now);

    /// \brief The number of messages held (pushed, not dropped, not yet released).
    [[nodiscard]] std::size_t held() const;

   private:
    /// \brief One held message with its release time and push order.
    struct Held {
        Clock::time_point release_at;
        std::uint64_t order = 0;
        std::vector<std::byte> message;
    };

    LinkConditions m_conditions;
    std::mt19937 m_rng;
    std::uint64_t m_next_order = 0;
    std::vector<Held> m_held;
};

}  // namespace unbound
