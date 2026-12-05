/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tests/stress/link_conditioner.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/net/fragment.hpp"

namespace unbound {

double messageLossProbability(double loss_pct, std::size_t datagrams) {
    return 1.0 - std::pow(1.0 - loss_pct / 100.0, static_cast<double>(datagrams));
}

LinkConditioner::LinkConditioner(LinkConditions conditions, std::uint32_t seed)
    : m_conditions(conditions), m_rng(seed) {}

void LinkConditioner::push(Clock::time_point now, std::vector<std::byte> message) {
    std::size_t const datagrams = fragmentPayload(message, 0).size();
    double const draw = std::uniform_real_distribution<double>(0.0, 1.0)(m_rng);
    if (draw < messageLossProbability(m_conditions.loss_pct, datagrams)) return;
    int extra_ms = 0;
    if (m_conditions.jitter_ms > 0) {
        extra_ms = std::uniform_int_distribution<int>(0, m_conditions.jitter_ms)(m_rng);
    }
    auto const delay = std::chrono::milliseconds(m_conditions.ping_ms / 2 + extra_ms);
    m_held.push_back(Held{now + delay, m_next_order++, std::move(message)});
}

std::vector<std::vector<std::byte>> LinkConditioner::release(Clock::time_point now) {
    auto const split = std::stable_partition(m_held.begin(), m_held.end(),
                                             [now](Held const& h) { return h.release_at <= now; });
    std::sort(m_held.begin(), split, [](Held const& a, Held const& b) {
        if (a.release_at != b.release_at) return a.release_at < b.release_at;
        return a.order < b.order;
    });
    std::vector<std::vector<std::byte>> out;
    out.reserve(static_cast<std::size_t>(split - m_held.begin()));
    for (auto it = m_held.begin(); it != split; ++it) out.push_back(std::move(it->message));
    m_held.erase(m_held.begin(), split);
    return out;
}

std::size_t LinkConditioner::held() const { return m_held.size(); }

}  // namespace unbound
