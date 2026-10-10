#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/platform/socket_types.hpp"

namespace unbound {

/// \brief A real, non-blocking UDP socket behind the Channel interface -- the
///   production transport that LoopbackLink stands in for during tests and local
///   simulated-ping play.
/// \detail One datagram per message (UDP preserves message boundaries); a
///   serialized WorldState / PlayerInputState is expected to fit a single
///   datagram, which holds for the prototype's small worlds. MTU fragmentation
///   and large-snapshot chunking are a later concern.
///
///   Peering, via sendto/recvfrom (the socket is never connect()ed):
///   - Client side: connectTo(host, port) fixes the single peer (k_server_peer)
///     up front. receive() keeps that peer and DROPS datagrams from anyone else
///     (a third party must not be able to inject snapshots).
///   - Server side: leave the peer set empty; receive() ADMITS each new sender
///     as its own peer (up to k_max_peers) and tags every arrival with it, so N
///     clients never share a slot. A client rejoining on a fresh ephemeral port
///     is simply a new peer -- the host retires the stale one on its own
///     liveness timeout. With setLatchFilter, only a datagram starting with the
///     given byte (the app's Hello) may admit a new peer, and every other
///     stranger datagram is dropped -- so a stray packet can neither open a slot
///     nor reach the protocol layer.
///   - Admission token: setLatchFilter also mints a random per-session secret
///     and starts requiring a token derived from it. The token itself is NOT
///     one shared value -- it is bound to the sender's exact (address, port),
///     so a token minted for one address is worthless presented from another
///     (see m_session_secret and udp_channel.cpp's tokenForAddress). A Hello
///     without the right trailing 8 bytes never allocates a Peer -- the socket
///     answers it directly (out-of-band, like a TCP SYN cookie) with that
///     address's own token instead, so a legitimate client's OWN channel
///     learns it from that reply and attaches it to its next retry
///     automatically (see sendTo/broadcast); nothing in net/messages.hpp or
///     the app needs to know a token exists. A forged Hello from a spoofed
///     source never sees that reply (it was addressed to the address it
///     claimed, not the sender) and so can never learn the one token that
///     would work -- it costs the server one comparison and one reply
///     datagram, never a slot.
///     Once admitted, every further datagram from that peer is checked the
///     same way and dropped (not the peer -- just that one datagram) on a
///     mismatch.
///
///   sendTo() to an unknown peer, and broadcast() with no peers, are silent
///   no-ops.
class UdpChannel : public Channel {
   public:
    /// \brief At most this many concurrent peers on one server socket -- the
    ///   bound on what a Hello flood can allocate.
    /// \detail Well past the player counts a prototype listen-server serves.
    static constexpr std::size_t k_max_peers = 72;

    /// \brief Binds a non-blocking UDP socket on all interfaces to `local_port`
    ///   (0 = OS-assigned ephemeral).
    /// \throws std::runtime_error on failure.
    explicit UdpChannel(std::uint16_t local_port = 0);
    ~UdpChannel() override;

    UdpChannel(UdpChannel&& other) noexcept;
    UdpChannel& operator=(UdpChannel&& other) noexcept;
    UdpChannel(UdpChannel const&) = delete;
    UdpChannel& operator=(UdpChannel const&) = delete;

    /// \brief The actually-bound local port (resolves an ephemeral 0 to the real
    ///   value), so the peer can be told where to send.
    std::uint16_t localPort() const;

    /// \brief Fix the single peer explicitly (client side): sends target it and
    ///   receive() drops everyone else.
    void connectTo(std::string const& host, std::uint16_t port);

    /// \brief True iff \p host is a dotted-quad IPv4 literal connectTo accepts ("10.0.0.2").
    /// \detail False for "", hostnames, IPv6 literals, "1.2.3", "1.2.3.4:7777", leading/trailing
    ///   spaces. Pure; opens no socket.
    [[nodiscard]] static bool isIpv4Literal(std::string const& host);

    /// \brief When on, receive() prints one "[net] first datagram from a.b.c.d:port" line per
    ///   newly admitted peer. Default off.
    void setLogNewPeers(bool on) { m_log_new_peers = on; }

    /// \brief Server side: only datagrams whose first byte equals `first_byte`
    ///   may admit a NEW peer; other datagrams from unknown senders are dropped.
    /// \detail The transport stays protocol-agnostic -- the app passes its own
    ///   handshake byte (MessageType::k_hello). Also switches on the per-session
    ///   admission token (see the class comment): every datagram that could open
    ///   or use a slot is now required to carry it.
    /// \todo ISSUE 26-07-03-01 Forged Hello can still displace the served UDP peer
    void setLatchFilter(std::uint8_t first_byte) { m_latch_first_byte = first_byte; }

    /// \brief Server side, OUT-OF-BAND queries: a non-peer datagram whose first byte equals
    ///   `request_first_byte` is answered directly to its sender with `responder()`'s bytes -- it
    ///   never admits a peer, never reaches the protocol layer, never disturbs a served session.
    /// \detail One responder PER request byte (a second call with the same byte replaces the
    ///   first); different bytes coexist -- the server browser's `k_server_info_request` and the
    ///   overview queries are served side by side. A non-peer datagram whose first byte has no
    ///   responder is dropped as before.
    void setQueryResponder(std::uint8_t request_first_byte,
                           std::function<std::vector<std::byte>()> responder) {
        m_query_responders[request_first_byte] = std::move(responder);
    }

    [[nodiscard]] bool hasPeer() const { return !m_peers.empty(); }
    [[nodiscard]] std::size_t peerCount() const { return m_peers.size(); }

    void sendTo(PeerId peer, std::vector<std::byte> payload) override;
    void broadcast(std::vector<std::byte> payload) override;

    /// \brief Drains every datagram currently queued on the socket.
    /// \detail A receive error that is interrupted (EINTR) or a connection-reset
    ///   (`SocketError::k_connection_reset` -- the Windows ICMP-port-unreachable
    ///   artefact described in the class comment) is skipped, not fatal: the drain keeps going,
    ///   so datagrams from OTHER peers already queued behind the one that produced the error are
    ///   still returned in this same call. Any other error ends the drain. The number of
    ///   consecutive such skipped errors is bounded, so a socket that returns nothing but errors
    ///   still returns control to the caller instead of spinning forever -- callers must not rely
    ///   on the exact bound, only that draining terminates.
    std::vector<Datagram> receive() override;
    void disconnect(PeerId peer) override;

    std::uint64_t bytesSent() const { return m_bytes_sent.load(std::memory_order_relaxed); }
    std::uint64_t bytesReceived() const { return m_bytes_received.load(std::memory_order_relaxed); }

   private:
    struct Peer {
        PeerId id = PeerId::k_none;
        std::uint32_t addr = 0;  // network byte order
        std::uint16_t port = 0;  // network byte order
    };

    void sendToAddress(std::uint32_t addr, std::uint16_t port, std::vector<std::byte> const& bytes);

    platform::SocketHandle m_fd = platform::k_invalid_socket;
    std::vector<Peer> m_peers;
    bool m_peers_fixed = false;  // connectTo was called -> admit nobody else
    std::uint32_t m_next_peer_id = 1;
    std::optional<std::uint8_t> m_latch_first_byte;  // see setLatchFilter
    bool m_log_new_peers = false;                    // see setLogNewPeers
    // See setQueryResponder: one responder per request first byte, keyed on it.
    std::unordered_map<std::uint8_t, std::function<std::vector<std::byte>()>> m_query_responders;
    // The per-session secret admission tokens are derived from (see the class
    // comment and udp_channel.cpp's tokenForAddress): minted once, up front,
    // whether or not setLatchFilter ever turns on enforcement -- cheap, and
    // keeps the enable/disable logic entirely in one place (the latch check).
    // Server side only. Binding each token to (address, port) rather than
    // handing out this value itself is what makes the round trip mean
    // something: it stops blind/spoofed floods, which is the
    // attack vector. It does NOT stop an attacker with many addresses it can
    // actually receive at (a real botnet) -- each such address can still
    // complete its own round trip and claim its own slot, same as any other
    // legitimate joiner. That residual is accepted; nothing short of
    // per-connection proof-of-work or an external identity system closes it,
    // and neither fits this prototype.
    std::uint64_t m_session_secret;
    // Client side only: the token this channel has learned -- for ITS OWN
    // address -- from the server's out-of-band challenge reply, attached to
    // every outgoing datagram from then on. Unset until the first reply
    // arrives.
    std::optional<std::uint64_t> m_learned_token;
    std::atomic<std::uint64_t> m_bytes_sent{0};
    std::atomic<std::uint64_t> m_bytes_received{0};
};

}  // namespace unbound
