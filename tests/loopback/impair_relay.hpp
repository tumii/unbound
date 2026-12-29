/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "tests/stress/link_conditioner.hpp"

namespace unbound::loopback {

/// \brief One direction's impairment: every message is delayed by delay_ms plus a uniform whole
///   number of ms in [0, jitter_ms], and lost with loss_pct percent per wire datagram
///   (LinkConditioner, tests/stress/link_conditioner.hpp). Jitter reorders.
struct Impairment {
    int delay_ms = 0;
    int jitter_ms = 0;
    double loss_pct = 0.0;
};

/// \brief A seeded UDP relay between N clients and one host port, one route per client.
/// \detail Per route: a front socket a client connects to (127.0.0.1:frontPort(route)) and a back
///   socket that sends to the host as one peer, so the host sees each route as its own client.
///   Whole messages are relayed unchanged (UdpChannel reassembles and re-fragments). The back
///   socket checks and removes the host's tag (UdpChannel::setHostTags); a client behind the relay
///   learns no token and gets its datagrams untagged. Up
///   (client to host) and down (host to client) are impaired independently; the drops and delays
///   are drawn from `seed` and the route index, in the order messages reach the relay. Down
///   messages before the route's first up message are dropped (no client address yet). A pump
///   thread runs every 500 µs from construction to destruction.
class ImpairRelay {
   public:
    /// \brief A relay to the host at 127.0.0.1:`host_port` with no route yet; starts the pump.
    /// \pre `host_port` is a bound UDP port on 127.0.0.1. Throws std::runtime_error when a socket
    ///   cannot be opened.
    ImpairRelay(std::uint16_t host_port, std::uint64_t seed);
    /// \brief Stops and joins the pump thread; held messages are discarded.
    ~ImpairRelay();

    ImpairRelay(ImpairRelay const&) = delete;
    ImpairRelay& operator=(ImpairRelay const&) = delete;
    ImpairRelay(ImpairRelay&&) = delete;
    ImpairRelay& operator=(ImpairRelay&&) = delete;

    /// \brief Adds a route with the given up and down impairment; returns its index (0, 1, ...).
    /// \detail The route's up conditioner is seeded with seed * 4 + 2 * route and its down one
    ///   with seed * 4 + 2 * route + 1 (truncated to 32 bits). Throws std::runtime_error when a
    ///   socket cannot be opened.
    std::size_t addRoute(Impairment up, Impairment down);
    /// \brief The port a client of `route` connects to.
    /// \pre route < routeCount().
    [[nodiscard]] std::uint16_t frontPort(std::size_t route) const;
    /// \brief The number of routes added so far.
    [[nodiscard]] std::size_t routeCount() const;
    /// \brief New impairment for messages of `route` that reach the relay after this call.
    /// \detail Messages already held keep their release time and are still delivered; nothing
    ///   is dropped by the change itself. `loss_pct = 100` cuts the direction (an outage). The new
    ///   conditioners are seeded as addRoute seeds the route's first ones. Within one pump pass
    ///   the messages of replaced conditioners go out before those of the current one.
    /// \pre route < routeCount(); delay_ms >= 0, jitter_ms >= 0, 0 <= loss_pct <= 100.
    void setImpairment(std::size_t route, Impairment up, Impairment down);

   private:
    /// \brief One client's sockets, conditioners and learned client address.
    struct Route {
        UdpChannel front;
        UdpChannel back;
        LinkConditioner up;
        LinkConditioner down;
        std::vector<LinkConditioner> retired_up;
        std::vector<LinkConditioner> retired_down;
        std::optional<PeerId> client_peer;
    };

    /// \brief The pump thread's loop: one pass over every route every 500 µs until stopped.
    void pumpLoop(std::stop_token const& stop);
    /// \brief One pass: relays what each route received up and down through its conditioners.
    void pumpOnce();

    std::uint16_t m_host_port;
    std::uint64_t m_seed;
    mutable std::mutex m_mutex;
    std::vector<std::unique_ptr<Route>> m_routes;
    std::jthread m_pump;
};

}  // namespace unbound::loopback
