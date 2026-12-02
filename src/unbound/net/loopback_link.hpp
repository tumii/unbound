/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/peer.hpp"

namespace unbound {

/// \brief Tunable conditions for the in-process link, all in whole sim ticks: the
///   link's clock IS the fixed sim tick, advanced explicitly via advance() -- no
///   wall clock, so a whole session is deterministic and reproducible from
///   `seed`.
/// \detail Models the three things that actually break netcode -- latency,
///   jitter (which causes reordering), and loss -- so the rollback/reconcile path
///   gets exercised under adversity.
struct LinkConditions {
    int latency_ticks = 0;          // base one-way delay, in ticks
    int jitter_ticks = 0;           // extra delay, uniform in [0, jitter_ticks]
    double drop_probability = 0.0;  // per-datagram, in [0, 1]
    std::uint64_t seed = 0x9E3779B97F4A7C15ULL;
};

/// \brief One server endpoint joined to N client endpoints by a single simulated
///   link.
/// \detail Whatever a client sends reaches the server tagged with that client's
///   PeerId; whatever the server sends reaches the peer it addressed (or all of
///   them), subject to the conditions above. Constructed with one client already
///   attached; addClient() attaches more, which is how a multi-joiner host is
///   driven deterministically in tests.
/// \todo ISSUE 26-10-26-04 LoopbackLink has no MTU or fragment loss
class LoopbackLink {
   public:
    explicit LoopbackLink(LinkConditions conditions = {});
    ~LoopbackLink();

    LoopbackLink(LoopbackLink const&) = delete;
    LoopbackLink& operator=(LoopbackLink const&) = delete;

    /// \brief The server end of the link (fully bidirectional). The server sends
    ///   snapshots on server().
    Channel& server();
    /// The client end of the link at `index` (fully bidirectional); a client
    /// sends inputs on its own client(i).
    Channel& client(std::size_t index = 0);
    /// Attach another client, returning its endpoint. Its PeerId is what the
    /// server sees on every datagram from it.
    Channel& addClient();
    [[nodiscard]] std::size_t clientCount() const { return m_pipes.size(); }
    /// The server-side PeerId of client `index` -- what a test asserts against
    /// when it needs to know which joiner a message was meant for.
    [[nodiscard]] PeerId peerOf(std::size_t index) const;

    /// \brief Advance the shared logical clock by one tick.
    /// \detail A datagram becomes deliverable once the clock reaches its
    ///   scheduled arrival tick.
    /// \pre Call once per sim tick, before draining inboxes.
    void advance();
    std::int64_t now() const { return m_now; }

   private:
    class Endpoint;
    struct InFlight {
        std::int64_t deliver_at;
        std::uint64_t seq;
        PeerId from;
        std::vector<std::byte> payload;
    };
    // One client's private pair of directed queues.
    struct Pipe {
        PeerId id;
        std::vector<InFlight> to_server;
        std::vector<InFlight> to_client;
    };

    // Enqueue onto `inbox`, applying drop, latency, and jitter via the
    // deterministic rng; `from` tags the arrival with its sender.
    void enqueue(std::vector<InFlight>& inbox, PeerId from, std::vector<std::byte> payload);
    // Remove and return every datagram now deliverable across `inboxes`, in
    // delivery order (earliest arrival first, ties by send order).
    std::vector<Datagram> drain(std::vector<std::vector<InFlight>*> const& inboxes);
    std::uint64_t nextRandom();
    // The pipe for `peer`, or nullptr when it has been disconnected/never existed.
    Pipe* pipeFor(PeerId peer);

    LinkConditions m_conditions;
    std::int64_t m_now = 0;
    std::uint64_t m_rng_state;
    std::uint64_t m_seq = 0;
    std::uint32_t m_next_peer_id = 1;
    // Stable addresses: endpoints hold references into these, so the pipes are
    // heap-owned and never move when another client is attached.
    std::vector<std::unique_ptr<Pipe>> m_pipes;
    std::unique_ptr<Endpoint> m_server;
    std::vector<std::unique_ptr<Endpoint>> m_clients;
};

}  // namespace unbound
