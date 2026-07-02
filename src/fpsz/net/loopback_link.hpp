#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "src/fpsz/net/channel.hpp"

namespace fpsz {

// Tunable conditions for the in-process link, all expressed in whole sim ticks
// (the link's clock IS the fixed 100Hz tick, advanced explicitly via advance()
// -- there is no wall clock, so a whole session over the link is deterministic
// and reproducible from `seed`). This is the dev/test stand-in for a real
// socket: it models the three things that actually break netcode -- latency,
// jitter (which causes reordering), and loss -- so the rollback/reconcile path
// gets exercised under adversity long before any OS socket exists.
struct LinkConditions {
    int latency_ticks = 0;          // base one-way delay, in ticks
    int jitter_ticks = 0;           // extra delay, uniform in [0, jitter_ticks]
    double drop_probability = 0.0;  // per-datagram, in [0, 1]
    std::uint64_t seed = 0x9E3779B97F4A7C15ULL;
};

// A pair of Channel endpoints joined by a single simulated link. Whatever one
// endpoint sends, the other receives, subject to the conditions above.
class LoopbackLink {
   public:
    explicit LoopbackLink(LinkConditions conditions = {});
    ~LoopbackLink();

    LoopbackLink(LoopbackLink const&) = delete;
    LoopbackLink& operator=(LoopbackLink const&) = delete;

    // The two ends of the same link, named by role (each is fully
    // bidirectional). The server sends snapshots on server(); the client sends
    // inputs on client().
    Channel& server();
    Channel& client();

    // Advance the shared logical clock by one tick. A datagram becomes
    // deliverable once the clock reaches its scheduled arrival tick. Call once
    // per sim tick, before draining inboxes.
    void advance();
    std::int64_t now() const { return m_now; }

   private:
    class Endpoint;
    struct Datagram {
        std::int64_t deliver_at;
        std::uint64_t seq;
        std::vector<std::byte> payload;
    };

    // Enqueue onto the pipe whose far end is `inbox`, applying drop, latency, and
    // jitter via the deterministic rng.
    void enqueue(std::vector<Datagram>& inbox, std::vector<std::byte> payload);
    // Remove and return every datagram in `inbox` now deliverable, in delivery
    // order (earliest arrival first, ties by send order).
    std::vector<std::vector<std::byte>> drain(std::vector<Datagram>& inbox);
    std::uint64_t nextRandom();

    LinkConditions m_conditions;
    std::int64_t m_now = 0;
    std::uint64_t m_rng_state;
    std::uint64_t m_seq = 0;
    std::vector<Datagram> m_to_server;  // datagrams the server endpoint will receive
    std::vector<Datagram> m_to_client;  // datagrams the client endpoint will receive
    std::unique_ptr<Endpoint> m_server;
    std::unique_ptr<Endpoint> m_client;
};

}  // namespace fpsz
