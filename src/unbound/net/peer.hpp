/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace unbound {

/// \brief Transport-local handle for one counterpart on a Channel.
/// \detail Ids are never reused within a channel's lifetime, so a client that
///   reconnects (a fresh ephemeral port, a new TCP connection) is always a NEW
///   peer -- the layer above can retire the old slot without ever confusing the
///   two.
enum class PeerId : std::uint32_t { k_none = 0 };

/// \brief The peer a client-side channel talks to: a client has exactly one
///   counterpart, and every transport names it the same, so client code can
///   address it without having heard from it first.
inline constexpr PeerId k_server_peer{1};

/// \brief One received message and who sent it.
/// \detail A server-side channel demultiplexes N senders; a client-side one
///   always reports k_server_peer.
struct Datagram {
    PeerId from = PeerId::k_none;
    std::vector<std::byte> bytes;
};

}  // namespace unbound
