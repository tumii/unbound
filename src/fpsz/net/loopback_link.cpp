#include "src/fpsz/net/loopback_link.hpp"

#include <algorithm>
#include <utility>

namespace fpsz {

// A thin Channel view over one directed pair of the link's pipes: send() pushes
// onto the pipe headed to the peer, receive() drains the pipe headed here.
class LoopbackLink::Endpoint : public Channel {
   public:
    Endpoint(LoopbackLink& link, std::vector<Datagram>& outbox, std::vector<Datagram>& inbox)
        : m_link(link), m_outbox(outbox), m_inbox(inbox) {}

    void send(std::vector<std::byte> payload) override {
        m_link.enqueue(m_outbox, std::move(payload));
    }
    std::vector<std::vector<std::byte>> receive() override { return m_link.drain(m_inbox); }

   private:
    LoopbackLink& m_link;
    std::vector<Datagram>& m_outbox;  // pipe headed to the peer's inbox
    std::vector<Datagram>& m_inbox;   // pipe headed to me
};

LoopbackLink::LoopbackLink(LinkConditions conditions)
    : m_conditions(conditions), m_rng_state(conditions.seed) {
    // The server sends toward the client's inbox and vice versa.
    m_server = std::make_unique<Endpoint>(*this, m_to_client, m_to_server);
    m_client = std::make_unique<Endpoint>(*this, m_to_server, m_to_client);
}

LoopbackLink::~LoopbackLink() = default;

Channel& LoopbackLink::server() { return *m_server; }
Channel& LoopbackLink::client() { return *m_client; }

void LoopbackLink::advance() { ++m_now; }

// splitmix64 -- a tiny, self-contained, deterministic generator. Fixed sequence
// for a given seed, so an entire session is reproducible (no std::random engine
// dependence, no wall clock).
std::uint64_t LoopbackLink::nextRandom() {
    m_rng_state += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = m_rng_state;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

void LoopbackLink::enqueue(std::vector<Datagram>& inbox, std::vector<std::byte> payload) {
    if (m_conditions.drop_probability > 0.0) {
        double const u = static_cast<double>(nextRandom() >> 11) * (1.0 / 9007199254740992.0);
        if (u < m_conditions.drop_probability) return;  // dropped in flight
    }
    std::int64_t delay = m_conditions.latency_ticks;
    if (m_conditions.jitter_ticks > 0) {
        delay += static_cast<std::int64_t>(
            nextRandom() % static_cast<std::uint64_t>(m_conditions.jitter_ticks + 1));
    }
    if (delay < 0) delay = 0;
    inbox.push_back({m_now + delay, m_seq++, std::move(payload)});
}

std::vector<std::vector<std::byte>> LoopbackLink::drain(std::vector<Datagram>& inbox) {
    std::vector<Datagram> ready;
    std::vector<Datagram> pending;
    for (Datagram& d : inbox) {
        if (d.deliver_at <= m_now)
            ready.push_back(std::move(d));
        else
            pending.push_back(std::move(d));
    }
    inbox = std::move(pending);
    // Deliver in arrival order: jitter can make a later-sent datagram arrive
    // before an earlier one (reordering); equal arrival ticks fall back to send
    // order so the result is deterministic.
    std::sort(ready.begin(), ready.end(), [](Datagram const& a, Datagram const& b) {
        return a.deliver_at != b.deliver_at ? a.deliver_at < b.deliver_at : a.seq < b.seq;
    });
    std::vector<std::vector<std::byte>> out;
    out.reserve(ready.size());
    for (Datagram& d : ready) out.push_back(std::move(d.payload));
    return out;
}

}  // namespace fpsz
