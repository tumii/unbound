/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/net/messages.hpp"
#include "unbound/state/world.hpp"

// A joined client's retry of a spawn request whose Welcome never came. The request rides the
// reliable stream; its answer, a Welcome, is a plain datagram that may be lost. A request sent
// inside the host's spawn-request interval is answered only once that interval has passed; the
// first retry wait includes the interval, so no re-send overtakes a deferred answer.

namespace unbound {

/// \brief Floor of the wait before a non-reserve spawn request is sent again for want of a
///   Welcome.
inline constexpr std::int64_t k_spawn_retry_min_rto_ns = 100'000'000;

/// \brief Multiple of the reliable stream's retransmission timeout that the first retry waits.
/// \detail The stream's timeout is sized for a one-datagram ack; a Welcome is a fragmented full
///   world, and a retry that overtakes it makes the host send a second Welcome, which the client
///   adopts as a rebuild.
inline constexpr std::int64_t k_spawn_retry_rto_factor = 2;

/// \brief Re-sends of one armed spawn request before the retry gives up.
inline constexpr int k_spawn_retry_max_resends = 5;

/// \brief The first retry wait for a stream whose retransmission timeout is `stream_rto_ticks`
///   (ReliableStream::rtoTicks(), in ticks of k_physics_tick_ns), against a host that answers a
///   spawn request no sooner than `host_interval_ns` after its previous admitted one:
///   max(0, host_interval_ns) + max(k_spawn_retry_min_rto_ns, k_spawn_retry_rto_factor *
///   max(0, stream_rto_ticks) * k_physics_tick_ns).
/// \detail Negative arguments count as 0. The client passes k_spawn_request_min_interval_ns
///   (server/game_host.hpp). Pure.
[[nodiscard]] std::int64_t spawnRetryRtoNs(std::int64_t stream_rto_ticks,
                                           std::int64_t host_interval_ns);

/// \brief Whether a re-sent non-reserve spawn request from the client playing `local_id` in
///   `world` can still draw a Welcome: true when `local_id` is k_unspawned_agent_id, when `world`
///   has no agent with that id, or when that agent's live.vitals.spawn_hold_remaining_ns is
///   above 0; false for a body whose hold is 0 (the host then only moves the spawn marker,
///   which draws no Welcome). Pure.
[[nodiscard]] bool spawnRetryAllowed(WorldState const& world, std::uint64_t local_id);

/// \brief Re-sends a non-reserve spawn request whose Welcome never came, with a doubling wait.
/// \detail Disarmed after construction. Time is any monotonic nanosecond clock the caller uses
///   for every call.
class SpawnRetry {
   public:
    /// \brief Arms the retry for `request`, just sent at `now_ns`: the first re-send falls due
    ///   at `now_ns + rto_ns`. Replaces an armed request and restarts the count.
    /// \pre `rto_ns >= 1`; otherwise behaviour is unspecified.
    void arm(SpawnRequestData const& request, std::int64_t now_ns, std::int64_t rto_ns);

    /// \brief Disarms (a Welcome was adopted, or the request is moot).
    void clear();

    /// \brief Whether a request is armed.
    [[nodiscard]] bool armed() const;

    /// \brief The request to send again now, or nullopt.
    /// \detail Disarmed: nullopt. Armed and `may_retry` false: disarms, nullopt. Armed and
    ///   `now_ns` before the due time: nullopt. Otherwise returns the armed request; this is
    ///   re-send k (1-based) and the next falls due at `now_ns + (rto_ns << k)`; after re-send
    ///   k_spawn_retry_max_resends it disarms instead. With rto 100 ms armed at 0 and polled
    ///   every 10 ms, re-sends come at 100, 300, 700, 1500 and 3100 ms, then never.
    [[nodiscard]] std::optional<SpawnRequestData> poll(std::int64_t now_ns, bool may_retry);

   private:
    std::optional<SpawnRequestData> m_request;  ///< the armed request; nullopt when disarmed
    std::int64_t m_rto_ns = 0;                  ///< the wait before the first re-send
    std::int64_t m_due_ns = 0;                  ///< when the next re-send falls due
    int m_resends = 0;                          ///< re-sends made since arm
};

}  // namespace unbound
