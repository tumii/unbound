#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/fpsz/net/channel.hpp"

namespace fpsz {

// A WebSocket (RFC 6455) transport behind the same datagram-flavored Channel
// interface as UdpChannel -- the browser-client leg of the plan: a browser
// cannot speak UDP, but its native WebSocket API delivers exactly what
// Channel promises (message-framed binary, boundaries preserved). Riding TCP
// it is reliable/ordered, which the snapshot-correction netcode tolerates
// trivially (it survives loss; it certainly survives no-loss).
//
// Modes, mirroring UdpChannel:
//   - Server: WebSocketChannel(listen_port) accepts ONE peer; the HTTP
//     upgrade handshake is the admission filter (junk TCP connections are
//     dropped), and a NEW successful handshake replaces the current peer --
//     the same re-latch semantics that make rejoin/browser-refresh work.
//   - Client: connectTo(host, port) performs the upgrade handshake
//     (briefly blocking; connection setup only), then everything is
//     non-blocking.
// send() before a peer exists is a silent no-op; receive() never blocks and
// doubles as the connection pump (accept/handshake progress happens there).
//
// Prototype limits (documented, not accidental): binary frames only (text is
// ignored), no fragmented messages (both ends are ours or a browser sending
// small binary blobs; a fragmented or oversized peer is dropped), best-effort
// sends (a would-block backpressure drop behaves like the UDP channel's lost
// datagram).
class WebSocketChannel : public Channel {
   public:
    // Server: listen on `listen_port` (0 = OS-assigned; see localPort()).
    // Throws std::runtime_error on socket/bind/listen failure.
    explicit WebSocketChannel(std::uint16_t listen_port);
    // Client: unconnected until connectTo().
    WebSocketChannel();
    ~WebSocketChannel() override;

    WebSocketChannel(WebSocketChannel&& other) noexcept;
    WebSocketChannel& operator=(WebSocketChannel&& other) noexcept;
    WebSocketChannel(WebSocketChannel const&) = delete;
    WebSocketChannel& operator=(WebSocketChannel const&) = delete;

    // The actually-bound listen port (server mode; resolves an ephemeral 0).
    std::uint16_t localPort() const;

    // Client mode: begin the TCP connect + WebSocket upgrade against a
    // server. NON-BLOCKING: the handshake progresses inside receive() pumps
    // and hasPeer() flips true once it completes -- callers that loop
    // "send Hello, pump receive()" (the session client) need no changes,
    // since sends before the socket opens are silently dropped like any
    // pre-peer send. Throws std::runtime_error only on immediate local
    // failures (bad address, no socket).
    void connectTo(std::string const& host, std::uint16_t port);

    bool hasPeer() const { return m_peer_fd >= 0 && m_open; }

    void send(std::vector<std::byte> payload) override;
    std::vector<std::vector<std::byte>> receive() override;

   private:
    void pumpAccept();
    void pumpServerHandshake();
    void pumpClientHandshake();
    void parseFrames(std::vector<std::vector<std::byte>>* out);
    void dropPeer();
    void sendRaw(std::uint8_t opcode, std::byte const* data, std::size_t size);

    int m_listen_fd = -1;  // server mode only
    int m_peer_fd = -1;
    bool m_client_mode = false;
    bool m_open = false;            // handshake completed
    std::string m_handshake_in;     // upgrade request/response accumulates here
    std::string m_handshake_out;    // client: unsent remainder of the upgrade request
    std::string m_expected_accept;  // client: the Sec-WebSocket-Accept we require
    std::vector<std::byte> m_recv_buffer;
    std::uint32_t m_mask_state = 0x12345678;  // client-mode frame mask sequence
};

}  // namespace fpsz
