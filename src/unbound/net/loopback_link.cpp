/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/loopback_link.hpp"

#include <algorithm>
#include <utility>

namespace unbound {

// A Channel view over the link. The server endpoint spans every pipe (it
// demultiplexes N clients); a client endpoint owns exactly one, and always
// reports/addresses k_server_peer.
class LoopbackLink::Endpoint : public Channel {
   public:
    // Server side: `pipe` unset.
    Endpoint(LoopbackLink& link, Pipe* pipe) : m_link(link), m_pipe(pipe) {}

    void sendTo(PeerId peer, std::vector<std::byte> payload) override {
        if (m_pipe != nullptr) {
            if (peer != k_server_peer) return;
            m_link.enqueue(m_pipe->to_server, m_pipe->id, std::move(payload));
            return;
        }
        if (Pipe* const pipe = m_link.pipeFor(peer); pipe != nullptr) {
            m_link.enqueue(pipe->to_client, k_server_peer, std::move(payload));
        }
    }

    void broadcast(std::vector<std::byte> payload) override {
        if (m_pipe != nullptr) {
            m_link.enqueue(m_pipe->to_server, m_pipe->id, std::move(payload));
            return;
        }
        for (std::unique_ptr<Pipe> const& pipe : m_link.m_pipes) {
            m_link.enqueue(pipe->to_client, k_server_peer, payload);
        }
    }

    std::vector<Datagram> receive() override {
        std::vector<std::vector<InFlight>*> inboxes;
        if (m_pipe != nullptr) {
            inboxes.push_back(&m_pipe->to_client);
        } else {
            for (std::unique_ptr<Pipe> const& pipe : m_link.m_pipes) {
                inboxes.push_back(&pipe->to_server);
            }
        }
        return m_link.drain(inboxes);
    }

    // Nothing to close on an in-process link: the pipes stay, so datagrams
    // already in flight (a refusal, say) still land. Who is still served is the
    // host's own bookkeeping.
    void disconnect(PeerId) override {}

   private:
    LoopbackLink& m_link;
    Pipe* m_pipe;  // null = the server endpoint (spans every pipe)
};

LoopbackLink::LoopbackLink(LinkConditions conditions)
    : m_conditions(conditions), m_rng_state(conditions.seed) {
    m_server = std::make_unique<Endpoint>(*this, nullptr);
    addClient();
}

LoopbackLink::~LoopbackLink() = default;

Channel& LoopbackLink::server() { return *m_server; }
Channel& LoopbackLink::client(std::size_t index) { return *m_clients.at(index); }

Channel& LoopbackLink::addClient() {
    m_pipes.push_back(std::make_unique<Pipe>(Pipe{PeerId{m_next_peer_id++}, {}, {}}));
    m_clients.push_back(std::make_unique<Endpoint>(*this, m_pipes.back().get()));
    return *m_clients.back();
}

PeerId LoopbackLink::peerOf(std::size_t index) const { return m_pipes.at(index)->id; }

LoopbackLink::Pipe* LoopbackLink::pipeFor(PeerId peer) {
    for (std::unique_ptr<Pipe> const& pipe : m_pipes) {
        if (pipe->id == peer) return pipe.get();
    }
    return nullptr;
}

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

void LoopbackLink::enqueue(std::vector<InFlight>& inbox, PeerId from,
                           std::vector<std::byte> payload) {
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
    inbox.push_back({m_now + delay, m_seq++, from, std::move(payload)});
}

std::vector<Datagram> LoopbackLink::drain(std::vector<std::vector<InFlight>*> const& inboxes) {
    std::vector<InFlight> ready;
    for (std::vector<InFlight>* inbox : inboxes) {
        std::vector<InFlight> pending;
        for (InFlight& d : *inbox) {
            if (d.deliver_at <= m_now)
                ready.push_back(std::move(d));
            else
                pending.push_back(std::move(d));
        }
        *inbox = std::move(pending);
    }
    // Deliver in arrival order: jitter can make a later-sent datagram arrive
    // before an earlier one (reordering); equal arrival ticks fall back to send
    // order so the result is deterministic, across pipes as much as within one.
    std::sort(ready.begin(), ready.end(), [](InFlight const& a, InFlight const& b) {
        return a.deliver_at != b.deliver_at ? a.deliver_at < b.deliver_at : a.seq < b.seq;
    });
    std::vector<Datagram> out;
    out.reserve(ready.size());
    for (InFlight& d : ready) out.push_back(Datagram{d.from, std::move(d.payload)});
    return out;
}

}  // namespace unbound
