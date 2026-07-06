#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "src/fpsz/net/channel.hpp"

namespace fpsz {

// A real, non-blocking UDP socket behind the Channel interface -- the production
// transport that LoopbackLink stands in for during tests and local
// simulated-ping play. One datagram per message (UDP preserves message
// boundaries); a serialized WorldState / PlayerInputState is expected to fit a
// single datagram, which holds for the prototype's small worlds. MTU
// fragmentation and large-snapshot chunking are a later concern.
//
// Peering, via sendto/recvfrom (the socket is never connect()ed):
//   - Client side: connectTo(host, port) fixes the peer up front. receive()
//     keeps that peer and DROPS datagrams from anyone else (a third party must
//     not be able to inject snapshots).
//   - Server side: leave the peer unset; receive() latches onto a sender so
//     send() replies to them, and can *re-latch* to a new sender -- which is
//     what makes a client rejoining on a fresh ephemeral port work (a
//     connect()ed socket would silently drop it). With setLatchFilter, only a
//     datagram starting with the given byte (the app's Hello) may latch or
//     re-latch, and every other stranger datagram is dropped -- so a stray
//     packet can neither steal the session nor reach the protocol layer.
//     (Full hijack protection still needs a session token: a forged Hello can
//     displace the peer. Flagged in side_findings.md.)
// send() before a peer exists is a silent no-op.
class UdpChannel : public Channel {
   public:
    // Binds a non-blocking UDP socket on the loopback interface (server side may
    // want a fixed port) to `local_port` (0 = OS-assigned ephemeral). Throws
    // std::runtime_error on failure.
    explicit UdpChannel(std::uint16_t local_port = 0);
    ~UdpChannel() override;

    UdpChannel(UdpChannel&& other) noexcept;
    UdpChannel& operator=(UdpChannel&& other) noexcept;
    UdpChannel(UdpChannel const&) = delete;
    UdpChannel& operator=(UdpChannel const&) = delete;

    // The actually-bound local port (resolves an ephemeral 0 to the real value),
    // so the peer can be told where to send.
    std::uint16_t localPort() const;

    // Fix the peer explicitly (client side): send() targets it and receive()
    // won't re-latch away from it.
    void connectTo(std::string const& host, std::uint16_t port);

    // Server side: only datagrams whose first byte equals `first_byte` may
    // (re)latch the peer; other datagrams from non-peer senders are dropped.
    // The transport stays protocol-agnostic -- the app passes its own
    // handshake byte (MessageType::k_hello).
    void setLatchFilter(std::uint8_t first_byte) { m_latch_first_byte = first_byte; }

    // Server side, OUT-OF-BAND queries: a non-peer datagram whose first byte
    // equals `request_first_byte` is answered directly to its sender with
    // `responder()`'s bytes -- it never latches, never reaches the protocol
    // layer, never disturbs the served session. This is what lets a server
    // browser ping "who are you / how full" while a game is running.
    void setQueryResponder(std::uint8_t request_first_byte,
                           std::function<std::vector<std::byte>()> responder) {
        m_query_first_byte = request_first_byte;
        m_query_responder = std::move(responder);
    }

    bool hasPeer() const { return m_has_peer; }

    void send(std::vector<std::byte> payload) override;
    std::vector<std::vector<std::byte>> receive() override;

   private:
    int m_fd = -1;
    bool m_has_peer = false;
    bool m_peer_fixed = false;                       // connectTo was called -> don't re-latch
    std::uint32_t m_peer_addr = 0;                   // network byte order
    std::uint16_t m_peer_port = 0;                   // network byte order
    std::optional<std::uint8_t> m_latch_first_byte;  // see setLatchFilter
    std::optional<std::uint8_t> m_query_first_byte;  // see setQueryResponder
    std::function<std::vector<std::byte>()> m_query_responder;
};

}  // namespace fpsz
