#pragma once

#include <cstddef>
#include <cstdint>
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
//     keeps that peer.
//   - Server side: leave the peer unset; receive() latches onto whoever last
//     sent, so send() replies to them. Crucially it *re-latches* on every
//     datagram, so a client that restarts on a new ephemeral port is picked up
//     automatically -- which is what makes rejoining work (a connect()ed socket
//     would silently drop the new client's packets).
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

    bool hasPeer() const { return m_has_peer; }

    void send(std::vector<std::byte> payload) override;
    std::vector<std::vector<std::byte>> receive() override;

   private:
    int m_fd = -1;
    bool m_has_peer = false;
    bool m_peer_fixed = false;      // connectTo was called -> don't re-latch
    std::uint32_t m_peer_addr = 0;  // network byte order
    std::uint16_t m_peer_port = 0;  // network byte order
};

}  // namespace fpsz
