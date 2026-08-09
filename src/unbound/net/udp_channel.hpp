#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/platform/socket_types.hpp"

namespace unbound {

// A real, non-blocking UDP socket behind the Channel interface -- the production
// transport that LoopbackLink stands in for during tests and local
// simulated-ping play. One datagram per message (UDP preserves message
// boundaries); a serialized WorldState / PlayerInputState is expected to fit a
// single datagram, which holds for the prototype's small worlds. MTU
// fragmentation and large-snapshot chunking are a later concern.
//
// Peering, via sendto/recvfrom (the socket is never connect()ed):
//   - Client side: connectTo(host, port) fixes the single peer (k_server_peer)
//     up front. receive() keeps that peer and DROPS datagrams from anyone else
//     (a third party must not be able to inject snapshots).
//   - Server side: leave the peer set empty; receive() ADMITS each new sender
//     as its own peer (up to k_max_peers) and tags every arrival with it, so N
//     clients never share a slot. A client rejoining on a fresh ephemeral port
//     is simply a new peer -- the host retires the stale one on its own
//     liveness timeout. With setLatchFilter, only a datagram starting with the
//     given byte (the app's Hello) may admit a new peer, and every other
//     stranger datagram is dropped -- so a stray packet can neither open a slot
//     nor reach the protocol layer. (Admission still needs a session token: a
//     forged Hello can occupy a slot -- tracked in ISSUES.md, "Forged-Hello
//     session hijack".)
// sendTo() to an unknown peer, and broadcast() with no peers, are silent
// no-ops.
class UdpChannel : public Channel {
   public:
    // At most this many concurrent peers on one server socket -- the bound on
    // what a Hello flood can allocate. Well past the player counts a prototype
    // listen-server serves.
    static constexpr std::size_t k_max_peers = 32;

    // Binds a non-blocking UDP socket on all interfaces to `local_port`
    // (0 = OS-assigned ephemeral). Throws std::runtime_error on failure.
    explicit UdpChannel(std::uint16_t local_port = 0);
    ~UdpChannel() override;

    UdpChannel(UdpChannel&& other) noexcept;
    UdpChannel& operator=(UdpChannel&& other) noexcept;
    UdpChannel(UdpChannel const&) = delete;
    UdpChannel& operator=(UdpChannel const&) = delete;

    // The actually-bound local port (resolves an ephemeral 0 to the real value),
    // so the peer can be told where to send.
    std::uint16_t localPort() const;

    // Fix the single peer explicitly (client side): sends target it and
    // receive() drops everyone else.
    void connectTo(std::string const& host, std::uint16_t port);

    // Server side: only datagrams whose first byte equals `first_byte` may
    // admit a NEW peer; other datagrams from unknown senders are dropped.
    // The transport stays protocol-agnostic -- the app passes its own
    // handshake byte (MessageType::k_hello).
    void setLatchFilter(std::uint8_t first_byte) { m_latch_first_byte = first_byte; }

    // Server side, OUT-OF-BAND queries: a non-peer datagram whose first byte
    // equals `request_first_byte` is answered directly to its sender with
    // `responder()`'s bytes -- it never admits a peer, never reaches the
    // protocol layer, never disturbs a served session. This is what lets a
    // server browser ping "who are you / how full" while a game is running.
    void setQueryResponder(std::uint8_t request_first_byte,
                           std::function<std::vector<std::byte>()> responder) {
        m_query_first_byte = request_first_byte;
        m_query_responder = std::move(responder);
    }

    [[nodiscard]] bool hasPeer() const { return !m_peers.empty(); }
    [[nodiscard]] std::size_t peerCount() const { return m_peers.size(); }

    void sendTo(PeerId peer, std::vector<std::byte> payload) override;
    void broadcast(std::vector<std::byte> payload) override;
    std::vector<Datagram> receive() override;
    void disconnect(PeerId peer) override;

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
    std::optional<std::uint8_t> m_query_first_byte;  // see setQueryResponder
    std::function<std::vector<std::byte>()> m_query_responder;
};

}  // namespace unbound
