#include "src/fpsz/net/websocket_channel.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace fpsz {

namespace {

constexpr std::size_t k_max_message = 65536;         // same cap as the UDP channel
constexpr std::size_t k_max_recv_buffer = 1 << 20;   // runaway stream guard
constexpr std::size_t k_max_handshake_bytes = 8192;  // upgrade request cap

[[noreturn]] void fail(char const* what) {
    throw std::runtime_error(std::string("WebSocketChannel: ") + what + ": " +
                             std::strerror(errno));
}

void setNonBlocking(int fd) {
    int const flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0 || ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) fail("set O_NONBLOCK");
}

// --- Minimal SHA-1 + base64, exactly enough for the RFC 6455 accept key.
// (Handshake-only; nothing here is used as a security primitive.) ---

struct Sha1 {
    std::uint32_t h[5] = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};

    static std::uint32_t rol(std::uint32_t v, int bits) { return (v << bits) | (v >> (32 - bits)); }

    void block(std::uint8_t const* p) {
        std::uint32_t w[80];
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<std::uint32_t>(p[i * 4]) << 24) |
                   (static_cast<std::uint32_t>(p[i * 4 + 1]) << 16) |
                   (static_cast<std::uint32_t>(p[i * 4 + 2]) << 8) |
                   static_cast<std::uint32_t>(p[i * 4 + 3]);
        }
        for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            std::uint32_t f = 0;
            std::uint32_t k = 0;
            if (i < 20) {
                f = (b & c) | ((~b) & d);
                k = 0x5A827999u;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1u;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDCu;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6u;
            }
            std::uint32_t const t = rol(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rol(b, 30);
            b = a;
            a = t;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
    }

    void digest(std::string const& message, std::uint8_t out[20]) {
        std::vector<std::uint8_t> padded(message.begin(), message.end());
        std::uint64_t const bit_len = static_cast<std::uint64_t>(padded.size()) * 8;
        padded.push_back(0x80);
        while (padded.size() % 64 != 56) padded.push_back(0);
        for (int i = 7; i >= 0; --i) {
            padded.push_back(static_cast<std::uint8_t>((bit_len >> (8 * i)) & 0xFF));
        }
        for (std::size_t off = 0; off < padded.size(); off += 64) block(padded.data() + off);
        for (int i = 0; i < 5; ++i) {
            out[i * 4] = static_cast<std::uint8_t>(h[i] >> 24);
            out[i * 4 + 1] = static_cast<std::uint8_t>(h[i] >> 16);
            out[i * 4 + 2] = static_cast<std::uint8_t>(h[i] >> 8);
            out[i * 4 + 3] = static_cast<std::uint8_t>(h[i]);
        }
    }
};

std::string base64(std::uint8_t const* data, std::size_t size) {
    static char const* alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (std::size_t i = 0; i < size; i += 3) {
        std::uint32_t v = static_cast<std::uint32_t>(data[i]) << 16;
        if (i + 1 < size) v |= static_cast<std::uint32_t>(data[i + 1]) << 8;
        if (i + 2 < size) v |= static_cast<std::uint32_t>(data[i + 2]);
        out.push_back(alphabet[(v >> 18) & 0x3F]);
        out.push_back(alphabet[(v >> 12) & 0x3F]);
        out.push_back(i + 1 < size ? alphabet[(v >> 6) & 0x3F] : '=');
        out.push_back(i + 2 < size ? alphabet[v & 0x3F] : '=');
    }
    return out;
}

// Sec-WebSocket-Accept = base64(SHA1(key + fixed GUID)) -- RFC 6455 4.2.2.
std::string acceptKeyFor(std::string const& client_key) {
    std::uint8_t digest[20];
    Sha1{}.digest(client_key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", digest);
    return base64(digest, sizeof(digest));
}

// The one header the server needs out of the upgrade request.
std::string extractWebSocketKey(std::string const& request) {
    static char const* header = "Sec-WebSocket-Key:";
    std::size_t pos = request.find(header);
    if (pos == std::string::npos) return {};
    pos += std::strlen(header);
    while (pos < request.size() && request[pos] == ' ') ++pos;
    std::size_t end = request.find("\r\n", pos);
    if (end == std::string::npos) return {};
    while (end > pos && request[end - 1] == ' ') --end;
    return request.substr(pos, end - pos);
}

}  // namespace

WebSocketChannel::WebSocketChannel(std::uint16_t listen_port) {
    m_listen_fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (m_listen_fd < 0) fail("socket");
    int const on = 1;
    ::setsockopt(m_listen_fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(listen_port);
    if (::bind(m_listen_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) fail("bind");
    if (::listen(m_listen_fd, 1) < 0) fail("listen");
    setNonBlocking(m_listen_fd);
}

WebSocketChannel::WebSocketChannel() : m_client_mode(true) {}

WebSocketChannel::~WebSocketChannel() {
    if (m_peer_fd >= 0) ::close(m_peer_fd);
    if (m_listen_fd >= 0) ::close(m_listen_fd);
}

WebSocketChannel::WebSocketChannel(WebSocketChannel&& other) noexcept
    : m_listen_fd(other.m_listen_fd),
      m_peer_fd(other.m_peer_fd),
      m_client_mode(other.m_client_mode),
      m_open(other.m_open),
      m_handshake_in(std::move(other.m_handshake_in)),
      m_recv_buffer(std::move(other.m_recv_buffer)),
      m_mask_state(other.m_mask_state) {
    other.m_listen_fd = -1;
    other.m_peer_fd = -1;
    other.m_open = false;
}

WebSocketChannel& WebSocketChannel::operator=(WebSocketChannel&& other) noexcept {
    if (this != &other) {
        if (m_peer_fd >= 0) ::close(m_peer_fd);
        if (m_listen_fd >= 0) ::close(m_listen_fd);
        m_listen_fd = other.m_listen_fd;
        m_peer_fd = other.m_peer_fd;
        m_client_mode = other.m_client_mode;
        m_open = other.m_open;
        m_handshake_in = std::move(other.m_handshake_in);
        m_recv_buffer = std::move(other.m_recv_buffer);
        m_mask_state = other.m_mask_state;
        other.m_listen_fd = -1;
        other.m_peer_fd = -1;
        other.m_open = false;
    }
    return *this;
}

std::uint16_t WebSocketChannel::localPort() const {
    sockaddr_in addr{};
    socklen_t len = sizeof(addr);
    if (::getsockname(m_listen_fd, reinterpret_cast<sockaddr*>(&addr), &len) < 0)
        fail("getsockname");
    return ntohs(addr.sin_port);
}

void WebSocketChannel::connectTo(std::string const& host, std::uint16_t port) {
    m_peer_fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (m_peer_fd < 0) fail("socket");
    int const on = 1;
    ::setsockopt(m_peer_fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
    setNonBlocking(m_peer_fd);  // even the TCP connect must not stall the sim thread
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (::inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1) fail("inet_pton");
    if (::connect(m_peer_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0 &&
        errno != EINPROGRESS) {
        fail("connect");
    }

    // The upgrade request is queued here and drained by receive() pumps once
    // the connect completes. The key is fixed: the accept-key check exists to
    // defeat caching proxies, not as authentication -- but we do verify the
    // server's echo so a non-WebSocket endpoint can't pass as connected.
    std::string const key_b64 = "ZnBzei13ZWJzb2NrZXQrKys=";
    m_handshake_out = "GET / HTTP/1.1\r\nHost: " + host +
                      "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                      "Sec-WebSocket-Key: " +
                      key_b64 + "\r\nSec-WebSocket-Version: 13\r\n\r\n";
    m_expected_accept = acceptKeyFor(key_b64);
    m_handshake_in.clear();
}

void WebSocketChannel::pumpClientHandshake() {
    // Phase 1: push the upgrade request out (also completes the TCP connect;
    // ENOTCONN/EAGAIN just mean "not yet").
    if (!m_handshake_out.empty()) {
        ssize_t const n =
            ::send(m_peer_fd, m_handshake_out.data(), m_handshake_out.size(), MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EWOULDBLOCK || errno == EAGAIN || errno == EINTR || errno == ENOTCONN ||
                errno == EALREADY || errno == EINPROGRESS) {
                return;
            }
            return dropPeer();  // connection refused / reset
        }
        m_handshake_out.erase(0, static_cast<std::size_t>(n));
        if (!m_handshake_out.empty()) return;
    }
    // Phase 2: collect the 101 response.
    char buf[512];
    for (;;) {
        ssize_t const n = ::recv(m_peer_fd, buf, sizeof(buf), 0);
        if (n == 0) return dropPeer();
        if (n < 0) {
            if (errno == EWOULDBLOCK || errno == EAGAIN) break;
            if (errno == EINTR) continue;
            return dropPeer();
        }
        m_handshake_in.append(buf, static_cast<std::size_t>(n));
        if (m_handshake_in.size() > k_max_handshake_bytes) return dropPeer();
    }
    std::size_t const end = m_handshake_in.find("\r\n\r\n");
    if (end == std::string::npos) return;  // incomplete
    if (m_handshake_in.find(" 101 ") == std::string::npos ||
        m_handshake_in.find(m_expected_accept) == std::string::npos) {
        return dropPeer();  // not a (correct) WebSocket server
    }
    // Anything past the header terminator is already frame bytes.
    std::string const leftover = m_handshake_in.substr(end + 4);
    m_recv_buffer.assign(reinterpret_cast<std::byte const*>(leftover.data()),
                         reinterpret_cast<std::byte const*>(leftover.data()) + leftover.size());
    m_handshake_in.clear();
    m_open = true;
}

void WebSocketChannel::dropPeer() {
    if (m_peer_fd >= 0) ::close(m_peer_fd);
    m_peer_fd = -1;
    m_open = false;
    m_handshake_in.clear();
    m_handshake_out.clear();
    m_recv_buffer.clear();
}

void WebSocketChannel::pumpAccept() {
    if (m_listen_fd < 0) return;
    // Only accept while peerless: a live session must not be killable by any
    // stray TCP connect (the UDP channel's Hello-filter equivalent). Rejoin
    // still works because the old connection's close (browser refresh, app
    // exit, crash RST) frees the slot first; a silently vanished peer is
    // eventually cleared by TCP itself. A stalled never-handshaking
    // connection parking the slot is an accepted prototype limit, same class
    // as the session-token gap (side_findings #2).
    if (m_peer_fd >= 0) return;
    int const fd = ::accept(m_listen_fd, nullptr, nullptr);
    if (fd < 0) return;  // nothing pending
    int const on = 1;
    ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
    setNonBlocking(fd);
    m_peer_fd = fd;
}

void WebSocketChannel::pumpServerHandshake() {
    char buf[1024];
    for (;;) {
        ssize_t const n = ::recv(m_peer_fd, buf, sizeof(buf), 0);
        if (n == 0) return dropPeer();  // closed mid-handshake
        if (n < 0) {
            if (errno == EWOULDBLOCK || errno == EAGAIN) break;
            if (errno == EINTR) continue;
            return dropPeer();
        }
        m_handshake_in.append(buf, static_cast<std::size_t>(n));
        if (m_handshake_in.size() > k_max_handshake_bytes) return dropPeer();
    }
    std::size_t const end = m_handshake_in.find("\r\n\r\n");
    if (end == std::string::npos) return;  // incomplete
    std::string const key = extractWebSocketKey(m_handshake_in);
    if (key.empty()) return dropPeer();  // not a WebSocket upgrade: junk HTTP/TCP
    std::string const response =
        "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
        "Sec-WebSocket-Accept: " +
        acceptKeyFor(key) + "\r\n\r\n";
    if (::send(m_peer_fd, response.data(), response.size(), 0) !=
        static_cast<ssize_t>(response.size())) {
        return dropPeer();  // tiny write failed: peer is not worth keeping
    }
    // A peer may pipeline its first frames right behind the upgrade request --
    // they're already ours, not the next handshake's.
    std::string const leftover = m_handshake_in.substr(end + 4);
    m_recv_buffer.assign(reinterpret_cast<std::byte const*>(leftover.data()),
                         reinterpret_cast<std::byte const*>(leftover.data()) + leftover.size());
    m_handshake_in.clear();
    m_open = true;
}

void WebSocketChannel::parseFrames(std::vector<std::vector<std::byte>>* out) {
    std::size_t pos = 0;
    for (;;) {
        if (m_recv_buffer.size() - pos < 2) break;
        std::uint8_t const b0 = std::to_integer<std::uint8_t>(m_recv_buffer[pos]);
        std::uint8_t const b1 = std::to_integer<std::uint8_t>(m_recv_buffer[pos + 1]);
        bool const fin = (b0 & 0x80) != 0;
        std::uint8_t const opcode = b0 & 0x0F;
        bool const masked = (b1 & 0x80) != 0;
        std::uint64_t len = b1 & 0x7F;
        std::size_t header = 2;
        if (len == 126) {
            if (m_recv_buffer.size() - pos < 4) break;
            len = (static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(m_recv_buffer[pos + 2]))
                   << 8) |
                  std::to_integer<std::uint8_t>(m_recv_buffer[pos + 3]);
            header = 4;
        } else if (len == 127) {
            // 64-bit lengths are far past our message cap: hostile or broken.
            return dropPeer();
        }
        if (!fin || opcode == 0x0 || len > k_max_message) return dropPeer();  // no fragmentation
        std::size_t const mask_bytes = masked ? 4 : 0;
        if (m_recv_buffer.size() - pos < header + mask_bytes + len) break;  // incomplete frame

        std::uint8_t mask[4] = {0, 0, 0, 0};
        if (masked) {
            for (int i = 0; i < 4; ++i) {
                mask[i] = std::to_integer<std::uint8_t>(m_recv_buffer[pos + header + i]);
            }
        }
        std::size_t const payload_at = pos + header + mask_bytes;
        if (opcode == 0x2) {  // binary: a Channel message
            std::vector<std::byte> message(len);
            for (std::uint64_t i = 0; i < len; ++i) {
                message[i] = m_recv_buffer[payload_at + i] ^ static_cast<std::byte>(mask[i % 4]);
            }
            out->push_back(std::move(message));
        } else if (opcode == 0x9) {  // ping -> pong with the same payload
            std::vector<std::byte> payload(len);
            for (std::uint64_t i = 0; i < len; ++i) {
                payload[i] = m_recv_buffer[payload_at + i] ^ static_cast<std::byte>(mask[i % 4]);
            }
            sendRaw(0xA, payload.data(), payload.size());
        } else if (opcode == 0x8) {  // close
            return dropPeer();
        }
        // Text (0x1) and pong (0xA) frames are ignored.
        pos = payload_at + len;
    }
    m_recv_buffer.erase(m_recv_buffer.begin(),
                        m_recv_buffer.begin() + static_cast<std::ptrdiff_t>(pos));
}

std::vector<std::vector<std::byte>> WebSocketChannel::receive() {
    std::vector<std::vector<std::byte>> out;
    // Accept/handshake progress first; only a fully-open peer's bytes are
    // ever parsed as frames.
    pumpAccept();
    if (m_peer_fd >= 0 && !m_open) {
        if (m_client_mode) {
            pumpClientHandshake();
        } else {
            pumpServerHandshake();
        }
    }
    if (m_peer_fd < 0 || !m_open) return out;

    char buf[4096];
    for (;;) {
        ssize_t const n = ::recv(m_peer_fd, buf, sizeof(buf), 0);
        if (n == 0) {
            dropPeer();
            return out;
        }
        if (n < 0) {
            if (errno == EWOULDBLOCK || errno == EAGAIN) break;
            if (errno == EINTR) continue;
            dropPeer();
            return out;
        }
        m_recv_buffer.insert(m_recv_buffer.end(), reinterpret_cast<std::byte const*>(buf),
                             reinterpret_cast<std::byte const*>(buf) + n);
        if (m_recv_buffer.size() > k_max_recv_buffer) {
            dropPeer();
            return out;
        }
    }
    parseFrames(&out);
    return out;
}

void WebSocketChannel::sendRaw(std::uint8_t opcode, std::byte const* data, std::size_t size) {
    if (m_peer_fd < 0 || !m_open) return;
    std::vector<std::byte> frame;
    frame.reserve(size + 8);
    frame.push_back(static_cast<std::byte>(0x80 | opcode));  // FIN + opcode
    std::uint8_t const mask_bit = m_client_mode ? 0x80 : 0x00;
    if (size < 126) {
        frame.push_back(static_cast<std::byte>(mask_bit | static_cast<std::uint8_t>(size)));
    } else {
        frame.push_back(static_cast<std::byte>(mask_bit | 126));
        frame.push_back(static_cast<std::byte>((size >> 8) & 0xFF));
        frame.push_back(static_cast<std::byte>(size & 0xFF));
    }
    std::uint8_t mask[4] = {0, 0, 0, 0};
    if (m_client_mode) {
        // RFC 6455 requires client->server masking; a simple LCG sequence is
        // fine here (masking defeats proxy cache poisoning, not attackers).
        m_mask_state = m_mask_state * 1664525u + 1013904223u;
        for (int i = 0; i < 4; ++i) {
            mask[i] = static_cast<std::uint8_t>(m_mask_state >> (8 * i));
            frame.push_back(static_cast<std::byte>(mask[i]));
        }
    }
    for (std::size_t i = 0; i < size; ++i) {
        frame.push_back(data[i] ^ static_cast<std::byte>(m_client_mode ? mask[i % 4] : 0));
    }
    // Best-effort, like the UDP channel: a clean would-block drops the whole
    // frame (indistinguishable from a lost datagram, which the netcode
    // already survives). But a PARTIAL write leaves half a frame in the TCP
    // stream -- the peer's parser would misread everything after it -- and a
    // broken pipe is dead anyway: both drop the peer.
    ssize_t const n = ::send(m_peer_fd, frame.data(), frame.size(), MSG_NOSIGNAL);
    if (n < 0) {
        if (errno != EWOULDBLOCK && errno != EAGAIN && errno != EINTR) dropPeer();
    } else if (static_cast<std::size_t>(n) != frame.size()) {
        dropPeer();  // truncated frame: the stream is unrecoverable
    }
}

void WebSocketChannel::send(std::vector<std::byte> payload) {
    if (payload.size() > k_max_message) return;
    sendRaw(0x2, payload.data(), payload.size());
}

}  // namespace fpsz
