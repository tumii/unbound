#include "src/fpsz/net/udp_channel.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace fpsz {

namespace {

// UDP's max payload; a serialized snapshot is far smaller for the prototype.
constexpr std::size_t k_max_datagram = 65536;

[[noreturn]] void fail(char const* what) {
    throw std::runtime_error(std::string("UdpChannel: ") + what + ": " + std::strerror(errno));
}

}  // namespace

UdpChannel::UdpChannel(std::uint16_t local_port) {
    m_fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (m_fd < 0) fail("socket");
    int const flags = ::fcntl(m_fd, F_GETFL, 0);
    if (flags < 0 || ::fcntl(m_fd, F_SETFL, flags | O_NONBLOCK) < 0) fail("set O_NONBLOCK");

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    // ANY, not LOOPBACK: a loopback bind can only ever hear same-machine
    // peers, which silently breaks real two-machine LAN play. The latch
    // filter (setLatchFilter) is the compensating guard on the open port.
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(local_port);
    if (::bind(m_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) fail("bind");
}

UdpChannel::~UdpChannel() {
    if (m_fd >= 0) ::close(m_fd);
}

UdpChannel::UdpChannel(UdpChannel&& other) noexcept
    : m_fd(other.m_fd),
      m_has_peer(other.m_has_peer),
      m_peer_fixed(other.m_peer_fixed),
      m_peer_addr(other.m_peer_addr),
      m_peer_port(other.m_peer_port),
      m_latch_first_byte(other.m_latch_first_byte),
      m_query_first_byte(other.m_query_first_byte),
      m_query_responder(std::move(other.m_query_responder)) {
    other.m_fd = -1;
    other.m_has_peer = false;
}

UdpChannel& UdpChannel::operator=(UdpChannel&& other) noexcept {
    if (this != &other) {
        if (m_fd >= 0) ::close(m_fd);
        m_fd = other.m_fd;
        m_has_peer = other.m_has_peer;
        m_peer_fixed = other.m_peer_fixed;
        m_peer_addr = other.m_peer_addr;
        m_peer_port = other.m_peer_port;
        m_latch_first_byte = other.m_latch_first_byte;
        m_query_first_byte = other.m_query_first_byte;
        m_query_responder = std::move(other.m_query_responder);
        other.m_fd = -1;
        other.m_has_peer = false;
    }
    return *this;
}

std::uint16_t UdpChannel::localPort() const {
    sockaddr_in addr{};
    socklen_t len = sizeof(addr);
    if (::getsockname(m_fd, reinterpret_cast<sockaddr*>(&addr), &len) < 0) fail("getsockname");
    return ntohs(addr.sin_port);
}

void UdpChannel::connectTo(std::string const& host, std::uint16_t port) {
    in_addr addr{};
    if (::inet_pton(AF_INET, host.c_str(), &addr) != 1) fail("inet_pton");
    m_peer_addr = addr.s_addr;  // already network byte order
    m_peer_port = htons(port);
    m_has_peer = true;
    m_peer_fixed = true;
}

void UdpChannel::send(std::vector<std::byte> payload) {
    if (!m_has_peer) return;  // no peer yet (server hasn't heard from a client)
    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_addr.s_addr = m_peer_addr;
    dest.sin_port = m_peer_port;
    // Best-effort, exactly like the wire: a failed send is silently dropped,
    // indistinguishable from a datagram lost in flight.
    ::sendto(m_fd, payload.data(), payload.size(), 0, reinterpret_cast<sockaddr*>(&dest),
             sizeof(dest));
}

std::vector<std::vector<std::byte>> UdpChannel::receive() {
    std::vector<std::vector<std::byte>> out;
    std::vector<std::byte> buf(k_max_datagram);
    for (;;) {
        sockaddr_in src{};
        socklen_t src_len = sizeof(src);
        ssize_t const n = ::recvfrom(m_fd, buf.data(), buf.size(), 0,
                                     reinterpret_cast<sockaddr*>(&src), &src_len);
        if (n < 0) {
            if (errno == EWOULDBLOCK || errno == EAGAIN) break;  // nothing more queued
            if (errno == EINTR) continue;
            break;  // any other error: stop draining this pass
        }
        bool const from_peer =
            m_has_peer && src.sin_addr.s_addr == m_peer_addr && src.sin_port == m_peer_port;
        if (!from_peer) {
            // Out-of-band query (server browser ping): answer the sender
            // directly, never latch, never deliver.
            if (m_query_first_byte && n >= 1 &&
                std::to_integer<std::uint8_t>(buf[0]) == *m_query_first_byte && m_query_responder) {
                std::vector<std::byte> const reply = m_query_responder();
                ::sendto(m_fd, reply.data(), reply.size(), 0, reinterpret_cast<sockaddr*>(&src),
                         src_len);
                continue;
            }
            if (m_peer_fixed) continue;  // client side: strangers can't inject
            // Server side: (re)latch onto the sender -- re-latching is what
            // makes a client rejoining on a fresh port work. With a latch
            // filter set, only the app's handshake byte may latch; any other
            // stranger datagram is dropped before it reaches the protocol.
            if (m_latch_first_byte &&
                (n < 1 || std::to_integer<std::uint8_t>(buf[0]) != *m_latch_first_byte)) {
                continue;
            }
            m_peer_addr = src.sin_addr.s_addr;
            m_peer_port = src.sin_port;
            m_has_peer = true;
        }
        out.emplace_back(buf.begin(), buf.begin() + n);
    }
    return out;
}

}  // namespace fpsz
