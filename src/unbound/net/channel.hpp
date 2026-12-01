/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <utility>
#include <vector>

#include "src/unbound/net/peer.hpp"

namespace unbound {

/// \brief Datagram-oriented transport seam (UDP-like: unreliable, unordered,
///   message-framed) between a server and its clients.
/// \detail Both directions carry nothing but byte blobs -- exactly what
///   sync/serialization produces -- so any implementation (LoopbackLink,
///   UdpChannel, WebSocketChannel) is a drop-in; the netcode above never knows
///   which it is talking to.
///
///   The seam is peer-addressed on BOTH sides, one interface for one and many: a
///   server channel tracks N peers, tags every arrival with its sender, and can
///   target one or all of them; a client channel is the degenerate case with the
///   single peer k_server_peer. That is what keeps two joiners from sharing a
///   slot -- the transport, not the protocol above it, is where "which client"
///   has to be answered.
class Channel {
   public:
    virtual ~Channel() = default;

    /// \brief Queue one datagram for delivery to `peer` (unknown peer: silently
    ///   dropped).
    /// \detail Whole-message: the link may drop, delay, or reorder it, but never
    ///   split or corrupt it (same guarantee a single UDP datagram gives).
    virtual void sendTo(PeerId peer, std::vector<std::byte> payload) = 0;

    /// Same as sendTo, to every currently known peer.
    virtual void broadcast(std::vector<std::byte> payload) = 0;

    /// \brief Take every datagram that has become deliverable to THIS endpoint
    ///   since the last call, in delivery order, each tagged with its sender, and
    ///   remove them from the inbox.
    virtual std::vector<Datagram> receive() = 0;

    /// \brief Forget/close `peer`.
    /// \detail A transport with a real connection (WebSocket) closes it; a
    ///   connectionless one just stops tracking the address, so the same client
    ///   can rejoin as a new peer.
    virtual void disconnect(PeerId peer) = 0;

    /// \brief One-peer convenience for client-side code: with a single peer, "to
    ///   my peer" and "to everyone" are the same datagram.
    void send(std::vector<std::byte> payload) { broadcast(std::move(payload)); }
};

}  // namespace unbound
