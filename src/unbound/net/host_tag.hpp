/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>

#include "src/unbound/net/messages.hpp"

namespace unbound {

/// \brief The first bytes a host's datagrams travel untagged with (UdpChannel::setHostTags): host
///   and client pass the same list.
/// \detail k_reliable carries its stream's epoch, the client's own random nonce, as proof.
///   k_join_refused must be readable by a client of another game version; a joined client takes a
///   raw one only while acceptsUnauthenticatedControl. Each kind here needs its own case in
///   provesHostAlive (session/joiner_link.hpp).
inline constexpr std::array<std::uint8_t, 2> k_untagged_host_messages{
    static_cast<std::uint8_t>(MessageType::k_reliable),
    static_cast<std::uint8_t>(MessageType::k_join_refused)};

}  // namespace unbound
