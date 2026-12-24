/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tests/loopback/impair_relay.hpp"

#include <chrono>
#include <string>
#include <utility>

#include "src/unbound/net/host_tag.hpp"

namespace unbound::loopback {
namespace {

/// \brief The pump's period.
constexpr std::chrono::microseconds k_pump_period{500};

/// \brief The LinkConditions that delay one direction by `impairment.delay_ms`: LinkConditioner
///   adds ping_ms / 2 per direction.
LinkConditions conditionsFor(Impairment impairment) {
    return LinkConditions{2 * impairment.delay_ms, impairment.jitter_ms, impairment.loss_pct};
}

/// \brief The 32-bit seed of `route`'s up (`direction` 0) or down (1) conditioner.
std::uint32_t seedFor(std::uint64_t seed, std::size_t route, std::uint64_t direction) {
    return static_cast<std::uint32_t>(seed * 4 + 2 * route + direction);
}

/// \brief Releases what `retired` and then `current` hold due at `now`, retired first, and drops
///   every retired conditioner that holds nothing afterwards.
std::vector<std::vector<std::byte>> releaseAll(std::vector<LinkConditioner>& retired,
                                               LinkConditioner& current,
                                               LinkConditioner::Clock::time_point now) {
    std::vector<std::vector<std::byte>> out;
    for (auto& old : retired) {
        for (auto& message : old.release(now)) out.push_back(std::move(message));
    }
    std::erase_if(retired, [](LinkConditioner const& old) { return old.held() == 0; });
    for (auto& message : current.release(now)) out.push_back(std::move(message));
    return out;
}

}  // namespace

ImpairRelay::ImpairRelay(std::uint16_t host_port, std::uint64_t seed)
    : m_host_port(host_port),
      m_seed(seed),
      m_pump([this](std::stop_token const& stop) { pumpLoop(stop); }) {}

ImpairRelay::~ImpairRelay() {
    m_pump.request_stop();
    if (m_pump.joinable()) m_pump.join();
}

std::size_t ImpairRelay::addRoute(Impairment up, Impairment down) {
    std::lock_guard const lock(m_mutex);
    std::size_t const index = m_routes.size();
    UdpChannel back(0);
    back.connectTo("127.0.0.1", m_host_port);
    back.setHostTags(k_untagged_host_messages);
    m_routes.push_back(std::make_unique<Route>(Route{
        .front = UdpChannel(0),
        .back = std::move(back),
        .up = LinkConditioner(conditionsFor(up), seedFor(m_seed, index, 0)),
        .down = LinkConditioner(conditionsFor(down), seedFor(m_seed, index, 1)),
        .retired_up = {},
        .retired_down = {},
        .client_peer = std::nullopt,
    }));
    return index;
}

std::uint16_t ImpairRelay::frontPort(std::size_t route) const {
    std::lock_guard const lock(m_mutex);
    return m_routes.at(route)->front.localPort();
}

std::size_t ImpairRelay::routeCount() const {
    std::lock_guard const lock(m_mutex);
    return m_routes.size();
}

void ImpairRelay::setImpairment(std::size_t route, Impairment up, Impairment down) {
    std::lock_guard const lock(m_mutex);
    Route& r = *m_routes.at(route);
    r.retired_up.push_back(
        std::exchange(r.up, LinkConditioner(conditionsFor(up), seedFor(m_seed, route, 0))));
    r.retired_down.push_back(
        std::exchange(r.down, LinkConditioner(conditionsFor(down), seedFor(m_seed, route, 1))));
}

void ImpairRelay::pumpLoop(std::stop_token const& stop) {
    while (!stop.stop_requested()) {
        pumpOnce();
        std::this_thread::sleep_for(k_pump_period);
    }
}

void ImpairRelay::pumpOnce() {
    std::lock_guard const lock(m_mutex);
    for (auto& route : m_routes) {
        Route& r = *route;
        for (auto& datagram : r.front.receive()) {
            r.client_peer = datagram.from;
            r.up.push(LinkConditioner::Clock::now(), std::move(datagram.bytes));
        }
        for (auto& message : releaseAll(r.retired_up, r.up, LinkConditioner::Clock::now())) {
            r.back.sendTo(k_server_peer, std::move(message));
        }
        for (auto& datagram : r.back.receive()) {
            r.down.push(LinkConditioner::Clock::now(), std::move(datagram.bytes));
        }
        auto released = releaseAll(r.retired_down, r.down, LinkConditioner::Clock::now());
        if (!r.client_peer) continue;
        for (auto& message : released) r.front.sendTo(*r.client_peer, std::move(message));
    }
}

}  // namespace unbound::loopback
