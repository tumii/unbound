/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/client/input_lead.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {

/// \file
/// What a networked client's k_inputs datagram carries besides its newest control: how many recent
/// controls ride along, and the authored actions the server has not acknowledged. Shared by the
/// app session and the stress client.

/// \brief How many recent controls a k_inputs datagram carries before the first round-trip
///   sample, and at most.
inline constexpr std::int64_t k_max_input_redundancy_ticks = 8;
static_assert(k_max_lead_margin_ticks + 2 <= k_max_input_redundancy_ticks);

/// \brief How many of the newest stamped controls (one per predicted tick) each k_inputs
///   datagram carries: k_max_input_redundancy_ticks while `round_trip` is empty, otherwise
///   leadMarginTicks(*round_trip) + 2. A copy sent more than margin + 1 ticks after the first
///   arrives after the host produced its tick. Pure.
/// \pre As leadMarginTicks for a present `round_trip`.
/// \detail The result lies in [k_min_lead_margin_ticks + 2, k_max_lead_margin_ticks + 2] = [4, 8]
///   for a present round trip and is non-decreasing in rttvar: rttvar 0 gives 4; 10 ms gives 4;
///   10 ms + 1 ns gives 5; 25 ms + 1 ns gives 8.
[[nodiscard]] std::int64_t inputRedundancyTicks(std::optional<RoundTripNs> round_trip);

/// \brief The most actions an ActionOutbox holds; add() drops the oldest beyond it.
inline constexpr std::size_t k_action_outbox_capacity = 256;

/// \brief A networked client's authored actions the server has not acknowledged, in seq order:
///   what every k_inputs datagram carries (encodeInputs) until a snapshot's actions_received or a
///   verdict covers it, or the late window closes. Shared by the joined client and the stress
///   client. Not thread-safe; one owner.
class ActionOutbox {
   public:
    /// \brief Appends `actions` (one predicted tick's, as GameClient::predict returns them).
    /// \pre Every seq is above every held seq and every tick at/after every held tick (true for
    ///   the actions of successive GameClient::predict calls).
    /// \detail An empty span changes nothing. When the count would exceed
    ///   k_action_outbox_capacity, the oldest held actions are dropped until it does not.
    void add(std::span<AgentAction const> actions);

    /// \brief Drops every held action whose seq is at/below `seq` (k_every_action_received drops
    ///   all). The server took them (a snapshot's actions_received, or the highest seq of a
    ///   verdict batch).
    void acknowledge(std::uint64_t seq);

    /// \brief Drops every held action for which actionPastLateWindow(action.tick,
    ///   `snapshot_tick`) holds: a server that produced `snapshot_tick` can no longer accept it.
    /// \pre `0 <= toNanos(snapshot_tick) <= 2^62`.
    void expire(TickPoint snapshot_tick);

    /// \brief Drops everything (a reconnect or a map change: the actions belong to a world the
    ///   server no longer holds for this client).
    void clear();

    /// \brief The held actions, oldest (lowest seq) first.
    [[nodiscard]] std::span<AgentAction const> held() const;

   private:
    std::vector<AgentAction> m_held;
};

}  // namespace unbound
