/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/platform/socket_types.hpp"

namespace unbound {

/// \brief A WebSocket (RFC 6455) transport behind the same datagram-flavored
///   Channel interface as UdpChannel -- the browser-client leg: a browser
///   cannot speak UDP, but its native WebSocket API delivers exactly what
///   Channel promises (message-framed binary, boundaries preserved).
/// \detail Riding TCP it is reliable/ordered, which the snapshot-correction
///   netcode tolerates trivially (it survives loss; it certainly survives
///   no-loss).
///
///   Modes, mirroring UdpChannel:
///   - Server: WebSocketChannel(listen_port) accepts up to k_max_peers
///     connections, each its own PeerId; the HTTP upgrade handshake is the
///     admission filter (junk TCP connections are dropped). A peer's slot is
///     freed when its connection closes (browser refresh, app exit, crash RST)
///     or when disconnect() closes it.
///   - Client: connectTo(host, port) performs the upgrade handshake
///     (non-blocking; see below), and its single peer is k_server_peer.
///   Sends before a peer exists are silent no-ops; receive() never blocks and
///   doubles as the connection pump (accept/handshake progress happens there).
///
///   Prototype limits (documented, not accidental): binary frames only (text is
///   ignored), no fragmented messages (both ends are ours or a browser sending
///   small binary blobs; a fragmented or oversized peer is dropped), best-effort
///   sends (a would-block backpressure drop behaves like the UDP channel's lost
///   datagram), and a connection that accepts but never completes its handshake
///   is dropped once k_handshake_deadline elapses (see below) rather than
///   holding its slot forever.
class WebSocketChannel : public Channel {
   public:
    /// \brief Concurrent connections a server-mode channel will hold, matching
    ///   the UDP channel's peer bound.
    static constexpr std::size_t k_max_peers = 72;
    /// \brief How long an accepted TCP connection may sit without completing
    ///   the WebSocket upgrade before receive() drops it -- a stalled or
    ///   hostile connect must not hold one of k_max_peers slots indefinitely.
    /// \detail Wall-clock, not sim-tick: this channel is driven by real sockets,
    ///   not the fixed tick.
    static constexpr std::chrono::milliseconds k_handshake_deadline{5000};

    /// \brief Server: listen on `listen_port` (0 = OS-assigned; see
    ///   localPort()).
    /// \detail `handshake_deadline` is a constructor param (not a fixed
    ///   constant) so tests can shrink it instead of sleeping the production
    ///   value.
    /// \throws std::runtime_error on socket/bind/listen failure.
    explicit WebSocketChannel(std::uint16_t listen_port,
                              std::chrono::milliseconds handshake_deadline = k_handshake_deadline);
    /// Client: unconnected until connectTo().
    WebSocketChannel();
    ~WebSocketChannel() override;

    WebSocketChannel(WebSocketChannel&& other) noexcept;
    WebSocketChannel& operator=(WebSocketChannel&& other) noexcept;
    WebSocketChannel(WebSocketChannel const&) = delete;
    WebSocketChannel& operator=(WebSocketChannel const&) = delete;

    /// The actually-bound listen port (server mode; resolves an ephemeral 0).
    std::uint16_t localPort() const;

    /// \brief Client mode: begin the TCP connect + WebSocket upgrade against a
    ///   server.
    /// \detail NON-BLOCKING: the handshake progresses inside receive() pumps
    ///   and hasPeer() flips true once it completes -- callers that loop "send
    ///   Hello, pump receive()" (the session client) need no changes, since
    ///   sends before the socket opens are silently dropped like any pre-peer
    ///   send.
    /// \throws std::runtime_error only on immediate local failures (bad
    ///   address, no socket).
    void connectTo(std::string const& host, std::uint16_t port);

    /// True once at least one peer has completed its handshake.
    [[nodiscard]] bool hasPeer() const;
    /// Peers with a completed handshake (server mode: how many clients are on).
    [[nodiscard]] std::size_t peerCount() const;

    void sendTo(PeerId peer, std::vector<std::byte> payload) override;
    void broadcast(std::vector<std::byte> payload) override;
    std::vector<Datagram> receive() override;
    void disconnect(PeerId peer) override;

   private:
    // One TCP connection: its own handshake progress, receive buffer, and id.
    struct Conn {
        PeerId id = PeerId::k_none;
        platform::SocketHandle fd = platform::k_invalid_socket;
        bool open = false;          // handshake completed
        std::string handshake_in;   // upgrade request/response accumulates here
        std::string handshake_out;  // client: unsent remainder of the upgrade request
        std::vector<std::byte> recv_buffer;
        // Server mode only: when pumpAccept() took this fd -- the clock
        // k_handshake_deadline is measured against, see receive().
        std::chrono::steady_clock::time_point accepted_at;
    };

    void pumpAccept();
    void pumpServerHandshake(Conn& conn);
    void pumpClientHandshake(Conn& conn);
    void parseFrames(Conn& conn, std::vector<Datagram>* out);
    void receiveInto(Conn& conn, std::vector<Datagram>* out);
    // Closes the socket and marks the connection for removal (its fd goes
    // invalid); dropped connections are erased at the end of the receive pump.
    void dropConn(Conn& conn);
    void sendRaw(Conn& conn, std::uint8_t opcode, std::byte const* data, std::size_t size);
    Conn* connFor(PeerId peer);

    platform::SocketHandle m_listen_fd = platform::k_invalid_socket;  // server mode only
    bool m_client_mode = false;
    std::vector<Conn> m_conns;
    std::uint32_t m_next_peer_id = 1;
    std::string m_expected_accept;            // client: the Sec-WebSocket-Accept we require
    std::uint32_t m_mask_state = 0x12345678;  // client-mode frame mask sequence
    std::chrono::milliseconds m_handshake_deadline = k_handshake_deadline;  // server mode only
};

}  // namespace unbound
